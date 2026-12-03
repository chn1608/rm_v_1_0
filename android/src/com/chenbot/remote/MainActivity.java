package com.chenbot.remote;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.GridLayout;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ArrayAdapter;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

import java.util.Locale;

/**
 * chen_bot_v_1_0 BLE remote.
 *
 * Sends the same V1.0 frames the wired link uses (see docs/PROTOCOL.md) and shows
 * the 36-byte status payload. All values are the firmware's own units: permille
 * for wheel output, microseconds for the servo, millivolts for the pack.
 */
public class MainActivity extends Activity implements BleLink.Listener {

    private static final int REQUEST_PERMISSIONS = 1;
    private static final int SPEED_PERMILLE = 300;   // gentle default for bench tests

    private BleLink link;
    private Protocol.Parser parser;
    private int sequence;

    private TextView statusView;
    private TextView telemetryView;
    private TextView logView;
    private ListView deviceList;
    private ArrayAdapter<String> deviceAdapter;
    private Button scanButton;
    private SeekBar servoBar;
    private TextView servoLabel;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private boolean polling;
    private long lastStatusAt;

    private final Runnable statusPoll = new Runnable() {
        @Override
        public void run() {
            if (!link.isConnected()) {
                polling = false;
                return;
            }
            send(Protocol.MSG_STATUS, null);
            ui.postDelayed(this, 500);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        parser = new Protocol.Parser();
        link = new BleLink(this, this);
        setContentView(buildUi());
        ensurePermissions();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        link.disconnect();
    }

    @Override
    protected void onPause() {
        super.onPause();
        /* Losing focus must stop the chassis; a reconnect never resumes it. */
        ui.removeCallbacksAndMessages(null);
        send(Protocol.MSG_MOTION, Protocol.motionPayload(0, 0));
        send(Protocol.MSG_STOP, null);
    }

    // ------------------------------------------------------------------ UI
    private View buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(24, 24, 24, 24);

        statusView = new TextView(this);
        statusView.setText("未连接");
        statusView.setTextSize(18);
        root.addView(statusView);

        LinearLayout topRow = new LinearLayout(this);
        topRow.setOrientation(LinearLayout.HORIZONTAL);
        scanButton = new Button(this);
        scanButton.setText("扫描");
        scanButton.setOnClickListener(v -> toggleScan());
        Button disconnect = new Button(this);
        disconnect.setText("断开");
        disconnect.setOnClickListener(v -> link.disconnect());
        topRow.addView(scanButton, weight(1));
        topRow.addView(disconnect, weight(1));
        root.addView(topRow);

        deviceAdapter = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1);
        deviceList = new ListView(this);
        deviceList.setAdapter(deviceAdapter);
        deviceList.setOnItemClickListener((parent, view, position, id) -> {
            BleLink.DeviceEntry entry = link.devices().get(position);
            link.connect(entry.device);                 /* 直连，不要求先配对 */
        });
        deviceList.setOnItemLongClickListener((parent, view, position, id) -> {
            BleLink.DeviceEntry entry = link.devices().get(position);
            new AlertDialog.Builder(this)
                    .setTitle(entry.label())
                    .setItems(new String[]{"直连（默认）", "AUTO 连接（直连失败时用）", "手动重连"},
                            (dialog, which) -> {
                                if (which == 0) {
                                    link.connect(entry.device);
                                } else if (which == 1) {
                                    link.connect(entry.device, true);
                                } else {
                                    link.disconnect();
                                    link.connect(entry.device);
                                }
                            })
                    .show();
            return true;
        });
        root.addView(deviceList, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 320));

        telemetryView = new TextView(this);
        telemetryView.setTextSize(15);
        telemetryView.setText("等待状态帧…");
        root.addView(telemetryView);

        root.addView(dPad());

        LinearLayout armRow = new LinearLayout(this);
        armRow.setOrientation(LinearLayout.HORIZONTAL);
        armRow.addView(actionButton("ARM", Protocol.MSG_ARM), weight(1));
        armRow.addView(actionButton("DISARM", Protocol.MSG_DISARM), weight(1));
        armRow.addView(actionButton("PING", Protocol.MSG_PING), weight(1));
        root.addView(armRow);

        servoLabel = new TextView(this);
        servoLabel.setText("舵机 1500 us");
        root.addView(servoLabel);
        servoBar = new SeekBar(this);
        servoBar.setMax(2000);
        servoBar.setProgress(1000);
        servoBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                servoLabel.setText(String.format(Locale.US, "舵机 %d us", 500 + progress));
            }

            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
                send(Protocol.MSG_SERVO, Protocol.servoPayload(500 + seekBar.getProgress()));
            }
        });
        root.addView(servoBar);

        logView = new TextView(this);
        logView.setTextSize(13);
        logView.setText("日志：\n");
        root.addView(logView);

        ScrollView scroll = new ScrollView(this);
        scroll.addView(root);
        return scroll;
    }

    private LinearLayout.LayoutParams weight(int w) {
        return new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, w);
    }

    private View dPad() {
        GridLayout grid = new GridLayout(this);
        grid.setColumnCount(3);
        grid.setRowCount(3);

        grid.addView(directionButton("↑", SPEED_PERMILLE, SPEED_PERMILLE), cell(1, 0));
        grid.addView(directionButton("←", -SPEED_PERMILLE, SPEED_PERMILLE), cell(0, 1));
        grid.addView(stopButton(), cell(1, 1));
        grid.addView(directionButton("→", SPEED_PERMILLE, -SPEED_PERMILLE), cell(2, 1));
        grid.addView(directionButton("↓", -SPEED_PERMILLE, -SPEED_PERMILLE), cell(1, 2));
        return grid;
    }

    private GridLayout.LayoutParams cell(int column, int row) {
        GridLayout.LayoutParams params = new GridLayout.LayoutParams();
        params.columnSpec = GridLayout.spec(column, 1f);
        params.rowSpec = GridLayout.spec(row, 1f);
        params.width = 0;
        params.height = ViewGroup.LayoutParams.WRAP_CONTENT;
        return params;
    }

    /** Re-sends the motion command while the button is held: the firmware stops
     *  the chassis when no command arrives for 200 ms, so a single write is not
     *  enough for a held key. */
    private Button directionButton(String text, final int left, final int right) {
        Button button = new Button(this);
        button.setText(text);
        button.setTextSize(22);
        final Runnable repeat = new Runnable() {
            @Override
            public void run() {
                send(Protocol.MSG_MOTION, Protocol.motionPayload(left, right));
                ui.postDelayed(this, 100);
            }
        };
        button.setOnTouchListener((v, event) -> {
            if (event.getAction() == MotionEvent.ACTION_DOWN) {
                ui.removeCallbacks(repeat);
                ui.post(repeat);
            } else if (event.getAction() == MotionEvent.ACTION_UP
                    || event.getAction() == MotionEvent.ACTION_CANCEL) {
                ui.removeCallbacks(repeat);
                send(Protocol.MSG_MOTION, Protocol.motionPayload(0, 0));
            }
            return false;
        });
        return button;
    }

    private Button stopButton() {
        Button button = new Button(this);
        button.setText("STOP");
        button.setTextSize(14);
        button.setOnClickListener(v -> send(Protocol.MSG_STOP, null));
        return button;
    }

    private Button actionButton(String text, final int type) {
        Button button = new Button(this);
        button.setText(text);
        button.setOnClickListener(v -> send(type, null));
        return button;
    }

    // ------------------------------------------------------------- actions
    private void toggleScan() {
        if (!link.isBluetoothReady()) {
            log("蓝牙未开启");
            return;
        }
        link.startScan();
        ui.postDelayed(this::refreshDevices, 800);
    }

    private void refreshDevices() {
        deviceAdapter.clear();
        for (BleLink.DeviceEntry entry : link.devices()) {
            deviceAdapter.add(entry.label());
        }
        if (scanButton != null) {
            scanButton.setText("扫描中…");
        }
    }

    private void send(int type, byte[] payload) {
        byte[] frame = Protocol.encode(type, sequence++, payload);
        if (!link.send(frame)) {
            log("发送失败（未连接）");
            return;
        }
        log(String.format(Locale.US, "TX 0x%02X %d B", type, frame.length));
    }

    // -------------------------------------------------------- link callback
    @Override
    public void onState(String text) {
        ui.post(() -> {
            statusView.setText(text);
            log(text);
            refreshDevices();
            if (text.startsWith("就绪")) {
                parser = new Protocol.Parser();   /* never reuse a half frame */
                if (!polling) {
                    polling = true;
                    ui.postDelayed(statusPoll, 100);
                }
            }
        });
    }

    @Override
    public void onChoices(java.util.List<String> labels, BleLink.ChannelChoice callback) {
        ui.post(() -> new AlertDialog.Builder(this)
                .setTitle("选择收发通道")
                .setItems(labels.toArray(new String[0]), (dialog, which) -> callback.select(which))
                .setCancelable(true)
                .show());
    }

    @Override
    public void onData(byte[] data) {
        for (byte b : data) {
            Protocol.Frame frame = parser.feed(b);
            if (frame != null) {
                ui.post(() -> handleFrame(frame));
            }
        }
    }

    private void handleFrame(Protocol.Frame frame) {
        switch (frame.type) {
            case Protocol.MSG_STATUS_REPLY:
                showStatus(frame);
                break;
            case Protocol.MSG_ACK:
                log("ACK " + frame.u8(0));
                break;
            case Protocol.MSG_NAK:
                log("NAK " + frame.u8(0));
                break;
            default:
                log(String.format(Locale.US, "RX 0x%02X %d B", frame.type, frame.payload.length));
                break;
        }
    }

    private void showStatus(Protocol.Frame f) {
        lastStatusAt = android.os.SystemClock.elapsedRealtime();
        if (f.payload.length < Protocol.STATUS_BYTES) {
            return;
        }
        int state = f.u8(1);
        int owner = f.u8(2);
        int flags = f.u8(3);
        int leftOut = f.s16(8);
        int rightOut = f.s16(10);
        int servoUs = f.u16(12);
        int batteryMv = f.u16(16);
        long faults = f.u32(20);
        long uptime = f.u32(24);
        boolean batteryValid = (flags & 0x02) != 0;
        telemetryView.setText(String.format(Locale.US,
                "状态 %s  控制权 %s\n电池 %s  舵机 %d us\n左 %d‰  右 %d‰  运行 %d s\n故障 0x%08X",
                stateName(state), ownerName(owner),
                batteryValid ? (batteryMv / 1000.0) + " V" : "--",
                servoUs, leftOut, rightOut, uptime, faults));
    }

    private String stateName(int state) {
        switch (state) {
            case 0: return "BOOT";
            case 1: return "SELF_TEST";
            case 2: return "STANDBY";
            case 3: return "LOCAL";
            case 4: return "REMOTE";
            case 5: return "FAULT";
            case 6: return "ESTOP";
            default: return "?" + state;
        }
    }

    private String ownerName(int owner) {
        switch (owner) {
            case 0: return "NONE";
            case 1: return "LOCAL";
            case 2: return "BLE";
            case 3: return "PC";
            default: return "?" + owner;
        }
    }

    private void log(String line) {
        logView.append(line + "\n");
    }

    // ----------------------------------------------------------- permissions
    private void ensurePermissions() {
        String[] needed;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            needed = new String[] { Manifest.permission.BLUETOOTH_SCAN,
                    Manifest.permission.BLUETOOTH_CONNECT };
        } else {
            needed = new String[] { Manifest.permission.ACCESS_FINE_LOCATION };
        }
        boolean missing = false;
        for (String permission : needed) {
            if (checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
                missing = true;
            }
        }
        if (missing) {
            requestPermissions(needed, REQUEST_PERMISSIONS);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        for (int result : results) {
            if (result != PackageManager.PERMISSION_GRANTED) {
                log("权限被拒绝，无法扫描 BLE");
                return;
            }
        }
    }
}
