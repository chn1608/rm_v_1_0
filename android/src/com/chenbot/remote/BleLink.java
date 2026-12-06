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
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.UUID;

/**
 * BLE transport with maximum compatibility (kept from V1.4.1, V1.5.0 build).
 *
 * Connection policy:
 *   - a previous system bond is never required to start a connection;
 *   - if the peripheral answers with an authentication error, ask the system to
 *     bond once and retry (the module's link-match password is 000000);
 *   - if the direct connection fails, the same device can be retried with
 *     autoConnect=true, which the stack keeps retrying in the background.
 *
 * Channel policy:
 *   - prefer the official ATK-BLE02 / MW579 transparent-UART service;
 *   - otherwise enumerate every service/characteristic, auto-select a plausible
 *     pair and let the user override the choice;
 *   - nothing is written before a channel is selected.
 */
public final class BleLink {

    private static final UUID SERVICE_UUID =
            UUID.fromString("9ecadc24-0ee5-a9e0-93f3-a3b50100406e");
    private static final UUID CHAR_TX = UUID.fromString("9ecadc24-0ee5-a9e0-93f3-a3b50300406e");
    private static final UUID CHAR_RX = UUID.fromString("9ecadc24-0ee5-a9e0-93f3-a3b50200406e");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");

    private static final int GATT_AUTH_FAILED = 5;
    private static final int GATT_INSUFFICIENT_ENCRYPTION = 15;

    /* Coarse link state for the UI status bar. */
    public static final int STATE_IDLE = 0;
    public static final int STATE_SCANNING = 1;
    public static final int STATE_CONNECTING = 2;
    public static final int STATE_DISCOVERING = 3;
    public static final int STATE_READY = 4;
    public static final int STATE_ERROR = 5;

    public interface Listener {
        void onState(String text);

        void onLinkState(int state, String detail);

        void onData(byte[] data);

        void onChoices(List<String> labels, ChannelChoice callback);
    }

    public interface ChannelChoice {
        void select(int index);
    }

    public static final class DeviceEntry {
        public final BluetoothDevice device;
        public final String name;
        public final int rssi;
        public final int bondState;

        DeviceEntry(BluetoothDevice device, String name, int rssi, int bondState) {
            this.device = device;
            this.name = name;
            this.rssi = rssi;
            this.bondState = bondState;
        }

        public String label() {
            String bond = bondState == BluetoothDevice.BOND_BONDED ? "已配对" : "未配对";
            return String.format(Locale.US, "%s  %s  %d dBm  %s",
                    name == null ? "(未命名)" : name, device.getAddress(), rssi, bond);
        }
    }

    private static final class Candidate {
        final BluetoothGattService service;
        final BluetoothGattCharacteristic write;
        final BluetoothGattCharacteristic notify;

        Candidate(BluetoothGattService s, BluetoothGattCharacteristic w, BluetoothGattCharacteristic n) {
            service = s;
            write = w;
            notify = n;
        }

        String label() {
            return String.format("%s | 写 %s | 通知 %s",
                    shortUuid(service.getUuid()), shortUuid(write.getUuid()),
                    notify == null ? "-" : shortUuid(notify.getUuid()));
        }
    }

    private static String shortUuid(UUID id) {
        String s = id.toString();
        return s.length() > 8 ? s.substring(0, 8) : s;
    }

    private final Context context;
    private final Listener listener;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final List<DeviceEntry> found = new ArrayList<>();
    private final List<Candidate> candidates = new ArrayList<>();

    private BluetoothAdapter adapter;
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic txChar;
    private BluetoothGattCharacteristic rxChar;
    private boolean scanning;

    private final Object writeLock = new Object();
    private final ArrayDeque<byte[]> writeQueue = new ArrayDeque<>();
    private boolean writing;
    private boolean tryNoResponse;
    private int generation;
    private boolean bondRequested;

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

    public boolean isConnected() {
        return gatt != null && txChar != null;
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
        listener.onLinkState(STATE_SCANNING, "扫描中");
        ScanSettings settings = new ScanSettings.Builder()
                .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
                .build();
        scanner.startScan(null, settings, scanCallback);   /* no name/service filter */
    }

    public void stopScan() {
        if (scanner != null && scanning) {
            try {
                scanner.stopScan(scanCallback);
            } catch (IllegalStateException ignored) {
                /* Bluetooth turned off mid-scan */
            }
        }
        scanning = false;
    }

    public void connect(BluetoothDevice device) {
        connect(device, false);
    }

    public void connect(BluetoothDevice device, boolean useAutoConnect) {
        stopScan();
        closeGatt();
        generation++;
        candidates.clear();
        clearQueue();
        bondRequested = false;
        listener.onState((useAutoConnect ? "AUTO 连接 " : "连接 ") + device.getAddress() + " …");
        listener.onLinkState(STATE_CONNECTING, device.getAddress());
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            gatt = device.connectGatt(context, useAutoConnect, gattCallback,
                    BluetoothDevice.TRANSPORT_LE);
        } else {
            gatt = device.connectGatt(context, useAutoConnect, gattCallback);
        }
    }

    public void disconnect() {
        generation++;
        clearQueue();
        listener.onState("已断开");
        listener.onLinkState(STATE_IDLE, "已断开");
        closeGatt();
    }

    private void closeGatt() {
        txChar = null;
        rxChar = null;
        if (gatt != null) {
            try {
                gatt.disconnect();
            } catch (Exception ignored) {
                /* already gone */
            }
            gatt.close();
            gatt = null;
        }
    }

    public boolean send(byte[] data) {
        if (gatt == null || txChar == null) {
            return false;
        }
        synchronized (writeLock) {
            if (writeQueue.size() >= 16) {
                writeQueue.pollFirst();
            }
            writeQueue.addLast(data);
        }
        pumpWrites();
        return true;
    }

    private void clearQueue() {
        synchronized (writeLock) {
            writeQueue.clear();
            writing = false;
        }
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
            int props = txChar.getProperties();
            boolean canNoResponse = (props & BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE) != 0;
            txChar.setWriteType(tryNoResponse && canNoResponse
                    ? BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
                    : BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
            txChar.setValue(next);
            if (!gatt.writeCharacteristic(txChar)) {
                writing = false;
                if (!tryNoResponse && canNoResponse) {
                    tryNoResponse = true;
                    writeQueue.addFirst(next);
                    pumpWrites();
                } else {
                    writeQueue.clear();
                    listener.onState("写入被拒（特征不支持当前写方式）");
                }
            }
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
            for (int i = 0; i < found.size(); ++i) {
                if (found.get(i).device.getAddress().equals(device.getAddress())) {
                    found.set(i, new DeviceEntry(device, name, result.getRssi(), device.getBondState()));
                    listener.onState("发现 " + found.size() + " 个设备");
                    return;
                }
            }
            found.add(new DeviceEntry(device, name, result.getRssi(), device.getBondState()));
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
                listener.onState("已连接 GATT，发现服务…");
                listener.onLinkState(STATE_DISCOVERING, "发现服务");
                g.discoverServices();
                return;
            }
            if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                String hint = status == 133 ? "（133：连接超时，可用 AUTO 连接重试）"
                        : status == GATT_AUTH_FAILED ? "（5：需要配对）" : "（status " + status + "）";
                listener.onState("连接断开 " + hint);
                listener.onLinkState(STATE_IDLE, "断开");
                clearQueue();
                closeGatt();
            }
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt g, int status) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                listener.onState("服务发现失败 status " + status);
                return;
            }
            pickCharacteristics(g);
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic ch, int status) {
            if (status == GATT_AUTH_FAILED || status == GATT_INSUFFICIENT_ENCRYPTION) {
                requestBond(g.getDevice());
            }
            synchronized (writeLock) {
                writing = false;
            }
            pumpWrites();
        }

        @Override
        public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor descriptor, int status) {
            if (status == GATT_AUTH_FAILED || status == GATT_INSUFFICIENT_ENCRYPTION) {
                requestBond(g.getDevice());
                return;
            }
            if (status == BluetoothGatt.GATT_SUCCESS) {
                listener.onState("就绪：可收发");
                listener.onLinkState(STATE_READY, "可收发");
            } else {
                listener.onState("订阅失败 status " + status + "（仅发送）");
                listener.onLinkState(STATE_READY, "仅发送");
            }
        }

        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic ch) {
            byte[] value = ch.getValue();
            if (value != null) {
                listener.onData(value);
            }
        }
    };

    private void requestBond(BluetoothDevice device) {
        if (bondRequested || device == null) {
            return;
        }
        bondRequested = true;
        listener.onState("设备要求配对，正在发起系统绑定（配对码 000000）…");
        try {
            device.createBond();
        } catch (Exception exc) {
            listener.onState("发起配对失败：" + exc.getClass().getSimpleName());
        }
    }

    private void pickCharacteristics(BluetoothGatt g) {
        BluetoothGattService official = g.getService(SERVICE_UUID);
        if (official != null) {
            txChar = official.getCharacteristic(CHAR_RX);
            rxChar = official.getCharacteristic(CHAR_TX);
            if (txChar != null) {
                listener.onState("已识别官方透传服务");
                finishChannel(g);
                return;
            }
        }
        candidates.clear();
        for (BluetoothGattService service : g.getServices()) {
            BluetoothGattCharacteristic write = null;
            BluetoothGattCharacteristic notify = null;
            for (BluetoothGattCharacteristic ch : service.getCharacteristics()) {
                int p = ch.getProperties();
                if (write == null && ((p & BluetoothGattCharacteristic.PROPERTY_WRITE) != 0
                        || (p & BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE) != 0)) {
                    write = ch;
                }
                if (notify == null && ((p & BluetoothGattCharacteristic.PROPERTY_NOTIFY) != 0
                        || (p & BluetoothGattCharacteristic.PROPERTY_INDICATE) != 0)) {
                    notify = ch;
                }
            }
            if (write != null) {
                candidates.add(new Candidate(service, write, notify));
            }
        }
        if (candidates.isEmpty()) {
            listener.onState("该设备没有可写特征，无法通信");
            listener.onLinkState(STATE_ERROR, "无可写特征");
            return;
        }
        final Candidate best = candidates.get(0);
        txChar = best.write;
        rxChar = best.notify;
        listener.onState("未找到官方服务，自动选择：" + best.label());
        List<String> labels = new ArrayList<>();
        for (Candidate c : candidates) {
            labels.add(c.label());
        }
        listener.onChoices(labels, index -> {
            if (index >= 0 && index < candidates.size()) {
                Candidate chosen = candidates.get(index);
                txChar = chosen.write;
                rxChar = chosen.notify;
                listener.onState("已选通道：" + chosen.label());
                finishChannel(gatt);
            }
        });
        finishChannel(g);
    }

    private void finishChannel(BluetoothGatt g) {
        if (txChar == null) {
            return;
        }
        if (rxChar == null) {
            listener.onState("就绪：仅发送（无可通知特征）");
            return;
        }
        g.setCharacteristicNotification(rxChar, true);
        BluetoothGattDescriptor descriptor = rxChar.getDescriptor(CCCD);
        if (descriptor == null) {
            listener.onState("就绪：仅发送（无 CCCD）");
            return;
        }
        descriptor.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if (!g.writeDescriptor(descriptor)) {
            listener.onState("CCCD 写入被拒（仅发送）");
        }
    }
}
