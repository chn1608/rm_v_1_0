package com.chenbot.remote;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.content.Context;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;

import java.util.ArrayList;
import java.util.List;
import java.util.UUID;

/**
 * Minimal BLE serial link.
 *
 * The ATK-BLE02 is delivered as a transparent UART bridge; its service and
 * characteristic UUIDs are not documented in the material we have, so the link
 * discovers them at runtime: the first writable characteristic is used for TX
 * and the first notifiable one for RX. If the vendor UUIDs are known later they
 * are preferred automatically.
 */
public final class BleLink {

    /* Official ATK-BLE02 / ATK-MW579 transparent-UART GATT (vendor manual V1.3):
     *   service 9ECADC24-...-A3B50100406E
     *   TX (module -> phone, notify) ...A3B50300406E
     *   RX (phone -> module, write)  ...A3B50200406E
     * No guessing: if this service is absent the link reports it instead of
     * binding to an unrelated writable characteristic. */
    private static final UUID SERVICE_UUID =
            UUID.fromString("9ecadc24-0ee5-a9e0-93f3-a3b50100406e");
    private static final UUID CHAR_TX =
            UUID.fromString("9ecadc24-0ee5-a9e0-93f3-a3b50300406e");
    private static final UUID CHAR_RX =
            UUID.fromString("9ecadc24-0ee5-a9e0-93f3-a3b50200406e");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");

    public interface Listener {
        void onState(String text);

        void onData(byte[] data);
    }

    private final Context context;
    private final Listener listener;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final List<DeviceEntry> found = new ArrayList<>();

    private BluetoothAdapter adapter;
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic txChar;
    private BluetoothGattCharacteristic rxChar;
    private boolean scanning;

    private final Object writeLock = new Object();
    private final java.util.ArrayDeque<byte[]> writeQueue = new java.util.ArrayDeque<>();
    private boolean writing;
    /** Bumped on every connect so late callbacks from an old link are ignored. */
    private int generation;

    public static final class DeviceEntry {
        public final BluetoothDevice device;
        public final String name;
        public final int rssi;

        DeviceEntry(BluetoothDevice device, String name, int rssi) {
            this.device = device;
            this.name = name;
            this.rssi = rssi;
        }

        @Override
        public String toString() {
            return (name == null ? "(未命名)" : name) + "  " + rssi + " dBm";
        }
    }

    public BleLink(Context context, Listener listener) {
        this.context = context;
        this.listener = listener;
        BluetoothManager manager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (manager != null) {
            adapter = manager.getAdapter();
        }
    }

    public boolean isBluetoothReady() {
        return adapter != null && adapter.isEnabled();
    }

    public List<DeviceEntry> devices() {
        return found;
    }

    public void startScan() {
        if (adapter == null || scanning) {
            return;
        }
        scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) {
            listener.onState("蓝牙未开启");
            return;
        }
        found.clear();
        scanning = true;
        listener.onState("扫描中…");
        scanner.startScan(scanCallback);
    }

    public void stopScan() {
        if (scanner != null && scanning) {
            scanner.stopScan(scanCallback);
        }
        scanning = false;
    }

    public void connect(BluetoothDevice device) {
        stopScan();
        generation++;
        clearQueue();
        if (gatt != null) {
            gatt.close();
            gatt = null;
        }
        txChar = null;
        rxChar = null;
        listener.onState("连接 " + device.getAddress() + " …");
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            gatt = device.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE);
        } else {
            gatt = device.connectGatt(context, false, gattCallback);
        }
    }

    public void disconnect() {
        generation++;
        clearQueue();
        if (gatt != null) {
            gatt.disconnect();
            gatt.close();
            gatt = null;
        }
        txChar = null;
        rxChar = null;
        listener.onState("已断开");
    }

    public boolean isConnected() {
        return gatt != null && txChar != null;
    }

    /** BLE allows one outstanding write; commands are queued and chained. */
    public boolean send(byte[] data) {
        if (gatt == null || txChar == null) {
            return false;
        }
        synchronized (writeLock) {
            if (writeQueue.size() >= 16) {
                writeQueue.pollFirst();      /* drop the oldest, keep the link live */
            }
            writeQueue.addLast(data);
        }
        pumpWrites();
        return true;
    }

    private void pumpWrites() {
        synchronized (writeLock) {
            if (writing || gatt == null || txChar == null) {
                return;
            }
            byte[] next = writeQueue.pollFirst();
            if (next == null) {
                return;
            }
            writing = true;
            txChar.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
            txChar.setValue(next);
            if (!gatt.writeCharacteristic(txChar)) {
                writing = false;
                writeQueue.clear();
                listener.onState("写入失败（链路忙或已断开）");
            }
        }
    }

    private void clearQueue() {
        synchronized (writeLock) {
            writeQueue.clear();
            writing = false;
        }
    }

    private final ScanCallback scanCallback = new ScanCallback() {
        @Override
        public void onScanResult(int callbackType, ScanResult result) {
            BluetoothDevice device = result.getDevice();
            String name = result.getScanRecord() != null ? result.getScanRecord().getDeviceName() : null;
            if (name == null) {
                name = device.getName();
            }
            if (name == null) {
                return;
            }
            for (DeviceEntry entry : found) {
                if (entry.device.getAddress().equals(device.getAddress())) {
                    return;
                }
            }
            found.add(new DeviceEntry(device, name, result.getRssi()));
            listener.onState("发现 " + found.size() + " 个设备");
        }

        @Override
        public void onScanFailed(int errorCode) {
            scanning = false;
            listener.onState("扫描失败：" + errorCode);
        }
    };

    private final BluetoothGattCallback gattCallback = new BluetoothGattCallback() {
        @Override
        public void onConnectionStateChange(BluetoothGatt g, int status, int newState) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                listener.onState("已连接，发现服务…");
                g.discoverServices();
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                txChar = null;
                rxChar = null;
                listener.onState("连接断开");
                g.close();
                if (gatt == g) {
                    gatt = null;
                }
            }
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt g, int status) {
            pickCharacteristics(g);
            if (txChar == null) {
                listener.onState("未找到可写特征值，无法发送");
                return;
            }
            if (rxChar == null) {
                listener.onState("就绪：仅发送（模块无可通知特征）");
                return;
            }
            /* Do not claim readiness until the CCCD write is confirmed. */
            listener.onState("订阅通知…");
            enableNotify(g);
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic ch, int status) {
            synchronized (writeLock) {
                writing = false;
            }
            pumpWrites();
        }

        @Override
        public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor descriptor, int status) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                listener.onState("就绪：可收发");
            } else {
                listener.onState("订阅失败：" + status + "（仅发送）");
            }
        }

        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic ch) {
            final byte[] value = ch.getValue();
            if (value != null) {
                listener.onData(value);
            }
        }
    };

    private void pickCharacteristics(BluetoothGatt g) {
        BluetoothGattService service = g.getService(SERVICE_UUID);
        if (service == null) {
            listener.onState("未找到官方 BLE 服务（模块型号/固件不符）");
            return;
        }
        txChar = service.getCharacteristic(CHAR_RX);   /* phone -> module */
        rxChar = service.getCharacteristic(CHAR_TX);   /* module -> phone */
        if (txChar == null) {
            listener.onState("官方服务缺少 RX 写特征");
        }
    }

    private void enableNotify(BluetoothGatt g) {
        if (rxChar == null) {
            return;
        }
        g.setCharacteristicNotification(rxChar, true);
        BluetoothGattDescriptor descriptor = rxChar.getDescriptor(CCCD);
        if (descriptor != null) {
            descriptor.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
            g.writeDescriptor(descriptor);
        }
    }
}
