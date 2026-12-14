package com.chenbot.remote;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.GridLayout;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

import java.util.List;
import java.util.Locale;

/**
 * chen_bot_v_1_0 remote, V1.5.3.
 *
 * Connection status bar: colour + text for the current BLE stage, the peer
 * address, TX/RX/error counters and the firmware identity reported by the
 * vehicle. Controls stay disabled until the link is actually ready. V1.5.2
 * firmware no longer requires the physical re-enable to arm; the e-stop is a
 * displayed diagnostic instead of an interlock.
 */
public class MainActivity extends Activity implements BleLink.Listener {

    private static final int REQUEST_PERMISSIONS = 1;
    private static final int SPEED_PERMILLE = 300;

    private static final int COLOR_IDLE = 0xFF9E9E9E;
    private static final int COLOR_BUSY = 0xFFF9A825;
    private static final int COLOR_READY = 0xFF2E7D32;
    private static final int COLOR_ERROR = 0xFFC62828;

    private BleLink link;
    private Protocol.Parser parser;
    private int sequence;

    private TextView stateText;
    private TextView peerText;
    private TextView counterText;
    private TextView versionText;
    private TextView telemetryView;
    private TextView logView;
    private TextView servoLabel;
    private ListView deviceList;
    private ArrayAdapter<String> deviceAdapter;
    private Button scanButton;
    private SeekBar servoBar;
    private LinearLayout controls;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private boolean polling;
    private int txCount;
    private int rxCount;
    private int errCount;
    private int linkState = BleLink.STATE_IDLE;
    private boolean relaxedPolicy;   /* firmware >= 1.5.2 */

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        parser = new Protocol.Parser();
        link = new BleLink(this, this);
        setContentView(buildUi());
        ensurePermissions();
        renderState(BleLink.STATE_IDLE, "未连接");
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        link.disconnect();
    }

    @Override
    protected void onPause() {
        super.onPause();
        ui.removeCallbacksAndMessages(null);
        if (linkState == BleLink.STATE_READY) {
            /* Leave the vehicle coasting to a stop, not latched off: a zero
             * motion command expires after 200 ms and the firmware ramps down.
             * A full STOP would also require a fresh physical re-enable, which
             * is the wrong price for switching apps. */
            send(Protocol.MSG_MOTION, Protocol.motionPayload(0, 0));
        }
    }

    // ------------------------------------------------------------------ UI

    private View buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(20, 16, 20, 16);

        /* ---- status bar ---- */
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setPadding(18, 12, 18, 12);
        bar.setBackgroundColor(COLOR_IDLE);

        stateText = new TextView(this);
        stateText.setTextSize(20);
        stateText.setTextColor(Color.WHITE);
        stateText.setText("● 未连接");

        peerText = new TextView(this);
        peerText.setTextSize(13);
        peerText.setTextColor(0xFFEEEEEE);
        peerText.setText("未选择设备");

        counterText = new TextView(this);
        counterText.setTextSize(12);
        counterText.setTextColor(0xFFEEEEEE);
        counterText.setText("TX 0 · RX 0 · 错误 0");

        versionText = new TextView(this);
        versionText.setTextSize(12);
        versionText.setTextColor(0xFFEEEEEE);
        versionText.setText("固件：--");

        bar.addView(stateText);
        bar.addView(peerText);
        bar.addView(counterText);
        bar.addView(versionText);
        root.addView(bar);

        /* ---- scan row ---- */
        LinearLayout topRow = new LinearLayout(this);
        topRow.setOrientation(LinearLayout.HORIZONTAL);
        scanButton = new Button(this);
        scanButton.setText("扫描设备");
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
        deviceList.setOnItemClickListener((parent, view, position, id) ->
                link.connect(link.devices().get(position).device));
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
        root.addView(deviceList, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 300));

        telemetryView = new TextView(this);
        telemetryView.setTextSize(15);
        telemetryView.setText("等待状态帧…");
        root.addView(telemetryView);

        /* ---- controls (disabled until ready) ---- */
        controls = new LinearLayout(this);
        controls.setOrientation(LinearLayout.VERTICAL);
        controls.setEnabled(false);
        controls.addView(dPad());

        LinearLayout armRow = new LinearLayout(this);
        armRow.setOrientation(LinearLayout.HORIZONTAL);
        armRow.addView(actionButton("ARM", Protocol.MSG_ARM), weight(1));
        armRow.addView(actionButton("DISARM", Protocol.MSG_DISARM), weight(1));
        armRow.addView(actionButton("PING", Protocol.MSG_PING), weight(1));
        controls.addView(armRow);

        servoLabel = new TextView(this);
        servoLabel.setText("舵机 1500 us");
        controls.addView(servoLabel);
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
        controls.addView(servoBar);
        root.addView(controls);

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
            log("蓝牙未开启，请先在系统里打开蓝牙");
            renderState(BleLink.STATE_ERROR, "蓝牙未开启");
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
        if (linkState == BleLink.STATE_SCANNING && scanButton != null) {
            scanButton.setText("扫描中…（" + deviceAdapter.getCount() + "）");
        }
    }

    private void send(int type, byte[] payload) {
        if (linkState != BleLink.STATE_READY) {
            log("未就绪，忽略发送（当前：" + stateLabel(linkState) + "）");
            return;
        }
        byte[] frame = Protocol.encode(type, sequence++, payload);
        if (!link.send(frame)) {
            log("发送失败：链路忙");
            ++errCount;
            updateCounters();
            return;
        }
        ++txCount;
        updateCounters();
    }

    // -------------------------------------------------------- link callback

    @Override
    public void onLinkState(int state, String detail) {
        ui.post(() -> renderState(state, detail));
    }

    @Override
    public void onState(String text) {
        ui.post(() -> {
            log(text);
            refreshDevices();
        });
    }

    @Override
    public void onData(byte[] data) {
        for (byte b : data) {
            Protocol.Frame frame = parser.feed(b);
            if (frame != null) {
                ++rxCount;
                ui.post(() -> {
                    updateCounters();
                    handleFrame(frame);
                });
            }
        }
    }

    @Override
    public void onChoices(List<String> labels, BleLink.ChannelChoice callback) {
        ui.post(() -> new AlertDialog.Builder(this)
                .setTitle("选择收发通道")
                .setItems(labels.toArray(new String[0]), (dialog, which) -> callback.select(which))
                .show());
    }

    private void renderState(int state, String detail) {
        linkState = state;
        int color;
        String text;
        switch (state) {
            case BleLink.STATE_SCANNING:
                color = COLOR_BUSY;
                text = "● 扫描中…";
                break;
            case BleLink.STATE_CONNECTING:
                color = COLOR_BUSY;
                text = "● 正在连接 " + detail;
                peerText.setText("目标：" + detail);
                break;
            case BleLink.STATE_DISCOVERING:
                color = COLOR_BUSY;
                text = "● 已连接，发现服务…";
                break;
            case BleLink.STATE_READY:
                color = COLOR_READY;
                text = "● 已就绪（" + detail + "）";
                if (detail != null && detail.contains("仅发送")) {
                    color = COLOR_BUSY;
                }
                startPolling();
                send(Protocol.MSG_VERSION, null);
                break;
            case BleLink.STATE_ERROR:
                color = COLOR_ERROR;
                text = "● 错误：" + detail;
                ++errCount;
                updateCounters();
                break;
            default:
                color = COLOR_IDLE;
                text = "● 未连接";
                stopPolling();
                break;
        }
        ((View) stateText.getParent()).setBackgroundColor(color);
        stateText.setText(text);
        if (state == BleLink.STATE_SCANNING) {
            scanButton.setText("扫描中…");
        } else if (state != BleLink.STATE_READY) {
            scanButton.setText("扫描设备");
        }
        setControlsEnabled(state == BleLink.STATE_READY);
        log("[状态] " + text.replace("● ", "") + (detail == null ? "" : " " + detail));
    }

    private String stateLabel(int state) {
        switch (state) {
            case BleLink.STATE_SCANNING: return "扫描中";
            case BleLink.STATE_CONNECTING: return "连接中";
            case BleLink.STATE_DISCOVERING: return "发现服务";
            case BleLink.STATE_READY: return "已就绪";
            case BleLink.STATE_ERROR: return "错误";
            default: return "未连接";
        }
    }

    private void setControlsEnabled(boolean enabled) {
        controls.setEnabled(enabled);
        for (int i = 0; i < controls.getChildCount(); ++i) {
            setEnabledDeep(controls.getChildAt(i), enabled);
        }
    }

    private void setEnabledDeep(View view, boolean enabled) {
        view.setEnabled(enabled);
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); ++i) {
                setEnabledDeep(group.getChildAt(i), enabled);
            }
        }
    }

    private void updateCounters() {
        counterText.setText(String.format(Locale.US, "TX %d · RX %d · 错误 %d", txCount, rxCount, errCount));
    }

    private void startPolling() {
        if (polling) {
            return;
        }
        polling = true;
        ui.postDelayed(statusPoll, 300);
    }

    private void stopPolling() {
        polling = false;
        ui.removeCallbacks(statusPoll);
    }

    private final Runnable statusPoll = new Runnable() {
        @Override
        public void run() {
            if (!polling || linkState != BleLink.STATE_READY) {
                polling = false;
                return;
            }
            send(Protocol.MSG_STATUS, null);
            ui.postDelayed(this, 500);
        }
    };

    private void handleFrame(Protocol.Frame frame) {
        switch (frame.type) {
            case Protocol.MSG_STATUS_REPLY:
                showStatus(frame);
                break;
            case Protocol.MSG_VERSION_REPLY:
                showVersion(frame);
                break;
            case Protocol.MSG_ACK:
                log("ACK " + frame.u8(0));
                break;
            case Protocol.MSG_NAK:
                showNak(frame);
                break;
            default:
                log(String.format(Locale.US, "RX 0x%02X %d B", frame.type, frame.payload.length));
                break;
        }
    }

    private void showNak(Protocol.Frame frame) {
        int reason = frame.u8(0);
        String text;
        switch (reason) {
            case Protocol.ACK_DENIED:
                text = "操作被拒绝（权限或状态不允许）";
                break;
            case Protocol.ACK_RANGE:
                text = "参数超出范围";
                break;
            case Protocol.ACK_UNKNOWN:
                text = "固件不认识该命令（版本不匹配？）";
                break;
            case Protocol.ACK_LENGTH:
                text = "载荷长度错误";
                break;
            case Protocol.ACK_NOT_ARMED:
                text = "尚未 ARM，先按 ARM";
                break;
            case Protocol.ACK_STATE:
                text = "当前状态不允许（先 STOP 再重试）";
                break;
            case Protocol.ACK_REENABLE:
                text = "需要先按车上【再使能】按钮，再 ARM";
                break;
            default:
                text = "NAK " + reason;
                break;
        }
        log(text);
        if (reason == Protocol.ACK_REENABLE) {
            telemetryView.setText("等待现场确认：\n请按下车身上的绿色【再使能】按钮，然后重新 ARM。");
        }
    }

    private void showVersion(Protocol.Frame f) {
        if (f.payload.length < 5) {
            return;
        }
        int major = f.u8(0);
        int minor = f.u8(1);
        int patch = f.u8(2);
        int profile = f.u8(3);
        int protocol = f.u8(4);
        relaxedPolicy = major > 1 || (major == 1 && (minor > 5 || (minor == 5 && patch >= 2)));
        long features = 0;
        if (f.payload.length >= 12) {
            features = (f.u8(9) & 0xFFL) | ((f.u8(10) & 0xFFL) << 8) | ((f.u8(11) & 0xFFL) << 16);
        }
        versionText.setText(String.format(Locale.US,
                "固件 V%d.%d.%d · %s · 协议 0x%02X\n功能 0x%06X%s%s%s",
                major, minor, patch, profileName(profile), protocol, features,
                (features & 0x01) != 0 ? " 动力" : "",
                (features & 0x02) != 0 ? " 编码器" : "",
                (features & 0x20) != 0 ? " 看门狗" : ""));
    }

    private String profileName(int profile) {
        switch (profile) {
            case 1: return "SIM";
            case 2: return "BENCH";
            case 3: return "RUN";
            default: return "PROFILE" + profile;
        }
    }

    private String faultNames(long faults) {
        if (faults == 0) {
            return "无";
        }
        StringBuilder text = new StringBuilder();
        String[] names = {"自检", "互锁", "链路", "超时", "设备", "急停", "电源", "参数",
                "通信", "看门狗", "超时抖动", "堵转", "编码器", "继电器", "存储"};
        for (int i = 0; i < names.length; ++i) {
            if ((faults & (1L << i)) != 0) {
                if (text.length() > 0) {
                    text.append(' ');
                }
                text.append(names[i]);
            }
        }
        return text.length() == 0 ? String.format(Locale.US, "0x%08X", faults) : text.toString();
    }

    private void showStatus(Protocol.Frame f) {
        if (f.payload.length < Protocol.STATUS_BYTES_V1) {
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
        boolean batteryValid = (flags & Protocol.FLAG_BATTERY) != 0;
        boolean powerOn = (flags & Protocol.FLAG_POWER) != 0;
        boolean layout2 = f.payload.length >= Protocol.STATUS_BYTES;

        int rpmLeft = layout2 ? f.s16(36) : 0;
        int rpmRight = layout2 ? f.s16(38) : 0;
        int k1Mv = layout2 ? f.u16(40) : 0;
        int k2Mv = layout2 ? f.u16(42) : 0;
        int flags2 = layout2 ? f.u8(46) : 0;
        boolean estop = (flags2 & Protocol.FLAG2_ESTOP) != 0;
        boolean canReenable = (flags2 & Protocol.FLAG2_REENABLE) != 0;

        StringBuilder text = new StringBuilder();
        text.append(String.format(Locale.US, "状态 %s · 控制权 %s\n", stateName(state), ownerName(owner)));
        text.append(String.format(Locale.US, "电池 %s · 舵机 %d us\n",
                batteryValid ? String.format(Locale.US, "%.2f V", batteryMv / 1000.0) : "--", servoUs));
        if (layout2) {
            text.append(String.format(Locale.US, "转速 L %d / R %d rpm\n", rpmLeft, rpmRight));
            if (k1Mv == Protocol.ABSENT_MV && k2Mv == Protocol.ABSENT_MV) {
                text.append("K1/K2 后电压 未装配（V3.2 C01：PA4/PA6 只在摄像头座）\n");
            } else {
                text.append(String.format(Locale.US, "K1 后 %.2f V · K2 后 %.2f V\n", k1Mv / 1000.0, k2Mv / 1000.0));
            }
        }
        text.append(String.format(Locale.US, "左 %d‰ 右 %d‰ · 运行 %d s\n", leftOut, rightOut, uptime));
        text.append("动力 ").append(powerOn ? "已闭合" : "断开");
        if (relaxedPolicy) {
            text.append(" · 急停 ").append(estop ? "触发（不拦截）" : "正常（仅显示）");
        } else {
            text.append(" · 急停 ").append(estop ? "触发" : "正常");
        }
        if (canReenable && !relaxedPolicy) {
            text.append(" · 可再使能");
        }
        text.append('\n').append("故障 ").append(faultNames(faults));
        telemetryView.setText(text.toString());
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
                renderState(BleLink.STATE_ERROR, "权限被拒绝");
                return;
            }
        }
    }
}
