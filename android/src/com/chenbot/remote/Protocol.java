package com.chenbot.remote;

/**
 * Wire format of the chen_bot_v_1_0 firmware (docs/PROTOCOL.md).
 *
 * A5 5A | version(0x10) | type | length | sequence (LE) | payload | CRC16 (LE)
 * CRC is CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xorout.
 */
public final class Protocol {

    public static final int HEADER0 = 0xA5;
    public static final int HEADER1 = 0x5A;
    public static final int VERSION = 0x10;
    public static final int MAX_PAYLOAD = 64;
    public static final int FRAME_MAX = MAX_PAYLOAD + 9;

    public static final int MSG_PING = 0x01;
    public static final int MSG_STATUS = 0x02;
    public static final int MSG_PARAM_GET = 0x03;
    public static final int MSG_PARAM_SET = 0x04;
    public static final int MSG_STOP = 0x05;
    public static final int MSG_ARM = 0x06;
    public static final int MSG_DISARM = 0x07;
    public static final int MSG_MOTION = 0x08;
    public static final int MSG_SERVO = 0x09;
    public static final int MSG_HEALTH = 0x0A;
    public static final int MSG_VERSION = 0x0B;
    public static final int MSG_FAULTS = 0x0C;
    public static final int MSG_PARAM_SAVE = 0x0D;
    public static final int MSG_MOTOR_DIAG = 0x0F;
    public static final int MSG_BUILD_INFO = 0x12;
    public static final int MSG_SYS_DIAG = 0x13;

    public static final int MSG_STATUS_REPLY = 0x82;
    public static final int MSG_PARAM_REPLY = 0x83;
    public static final int MSG_MOTION_REPLY = 0x88;
    public static final int MSG_HEALTH_REPLY = 0x8A;
    public static final int MSG_VERSION_REPLY = 0x8B;
    public static final int MSG_FAULTS_REPLY = 0x8C;
    public static final int MSG_MOTOR_DIAG_REPLY = 0x8F;
    public static final int MSG_ACK = 0x90;
    public static final int MSG_NAK = 0x91;
    public static final int MSG_BUILD_INFO_REPLY = 0x92;
    public static final int MSG_SYS_DIAG_REPLY = 0x93;

    /* Status payload layout 2 (V1.5.0) is 48 bytes. A firmware that still sends
     * the 36 byte layout 1 must decode, so only the fields past byte 35 are
     * "unknown" in that case. */
    public static final int STATUS_BYTES = 48;
    public static final int STATUS_BYTES_V1 = 36;

    /* V1.5.4 read-only queries.  Requests carry no payload; the firmware
     * answers inline with these fixed-size layout 1 replies. */
    public static final int MOTOR_DIAG_BYTES = 64;
    public static final int MOTOR_DIAG_LAYOUT = 1;
    public static final int BUILD_INFO_BYTES = 16;
    public static final int BUILD_INFO_LAYOUT = 1;
    public static final int BUILD_VERSION_MAX = 12;
    public static final int SYS_DIAG_BYTES = 64;
    public static final int SYS_DIAG_LAYOUT = 1;

    /* Status flags (byte 3). */
    /* STATUS offsets 40/42: 0xFFFF means the relay sense channel is not
     * fitted (V3.2 C01 removed PA4/PA6 from the expansion header). */
    public static final int ABSENT_MV = 0xFFFF;
    public static final int FLAG_MOTION = 0x01;
    public static final int FLAG_BATTERY = 0x02;
    public static final int FLAG_CURRENT = 0x04;
    public static final int FLAG_POWER = 0x08;
    public static final int FLAG_BLE = 0x10;
    public static final int FLAG_PC = 0x20;
    public static final int FLAG_K1 = 0x40;
    public static final int FLAG_K2 = 0x80;

    /* Status flags 2 (byte 46, layout 2 only). */
    public static final int FLAG2_ESTOP = 0x01;
    public static final int FLAG2_REENABLE = 0x02;
    public static final int FLAG2_ENCODER = 0x04;
    public static final int FLAG2_LINK_DEGRADED = 0x08;
    public static final int FLAG2_LINK_LOST = 0x10;
    public static final int FLAG2_IWDG = 0x20;
    public static final int FLAG2_SPEED_LOOP = 0x40;
    public static final int FLAG2_NVM = 0x80;

    /* VERSION features u24.  V1.5.4 adds bits 13/14; old firmware reports 0
     * for them, so hosts must feature-gate the two queries above. */
    public static final int FEATURE_ACTUATION = 0x0001;
    public static final int FEATURE_ENCODER = 0x0002;
    public static final int FEATURE_IWDG = 0x0020;
    public static final int FEATURE_MOTOR_DIAG = 0x2000;
    public static final int FEATURE_BUILD_INFO = 0x4000;
    public static final int FEATURE_SYS_DIAG = 0x8000;

    /* Status state/owner enum values (STATUS bytes 1 and 2). */
    public static final int STATE_STANDBY = 2;
    public static final int STATE_LOCAL = 3;
    public static final int STATE_REMOTE = 4;
    public static final int STATE_FAULT = 5;
    public static final int STATE_ESTOP = 6;
    public static final int OWNER_NONE = 0;
    public static final int OWNER_LOCAL = 1;
    public static final int OWNER_BLE = 2;
    public static final int OWNER_PC = 3;

    /* MOTOR_DIAG flags (byte 1). */
    public static final int DIAG_FLAG_MOTION_PERMITTED = 0x01;
    public static final int DIAG_FLAG_MOTOR_ENABLED = 0x02;
    public static final int DIAG_FLAG_K1_CMD = 0x04;
    public static final int DIAG_FLAG_K2_CMD = 0x08;
    public static final int DIAG_FLAG_SPEED_LOOP_ENABLED = 0x10;
    public static final int DIAG_FLAG_SPEED_LOOP_ENGAGED = 0x20;
    public static final int DIAG_FLAG_LEFT_RPM_VALID = 0x40;
    public static final int DIAG_FLAG_RIGHT_RPM_VALID = 0x80;

    /* MOTOR_DIAG flags3 (byte 18). */
    public static final int DIAG_FLAGS3_GUARD_TRIPPED = 0x01;
    public static final int DIAG_FLAGS3_LEFT_STALL = 0x02;
    public static final int DIAG_FLAGS3_RIGHT_STALL = 0x04;
    public static final int DIAG_FLAGS3_LEFT_BUDGET = 0x08;
    public static final int DIAG_FLAGS3_RIGHT_BUDGET = 0x10;
    public static final int DIAG_FLAGS3_ENCODER_READY = 0x20;
    public static final int DIAG_FLAGS3_LEFT_ENCODER_INVALID = 0x40;
    public static final int DIAG_FLAGS3_RIGHT_ENCODER_INVALID = 0x80;

    public static final int DIAG_LAST_DENY_NONE = 0xFF;
    public static final int DIAG_LINK_STAGE_OK = 0;
    public static final int DIAG_LINK_STAGE_DEGRADED = 1;
    public static final int DIAG_LINK_STAGE_LOST = 2;
    public static final int DIAG_GUARD_MODE_DISABLED = 0;
    public static final int DIAG_GUARD_MODE_PER_WHEEL_AND_BUDGET = 2;

    /* NAK reason codes (docs/PROTOCOL.md). */
    public static final int ACK_OK = 0;
    public static final int ACK_DENIED = 1;
    public static final int ACK_RANGE = 2;
    public static final int ACK_UNKNOWN = 3;
    public static final int ACK_LENGTH = 4;
    public static final int ACK_NOT_ARMED = 5;
    public static final int ACK_STATE = 6;
    public static final int ACK_REENABLE = 7;

    /* Fault bits. */
    public static final int FAULT_ESTOP = 1 << 5;
    public static final int FAULT_LINK = 1 << 2;
    public static final int FAULT_TIMEOUT = 1 << 3;
    public static final int FAULT_STALL = 1 << 11;
    public static final int FAULT_MOTOR = 1 << 15;

    private Protocol() {
    }

    public static int crc16(byte[] data, int offset, int length) {
        int crc = 0xFFFF;
        for (int i = 0; i < length; ++i) {
            crc ^= ((int) data[offset + i] & 0xFF) << 8;
            for (int bit = 0; bit < 8; ++bit) {
                crc = ((crc & 0x8000) != 0) ? ((crc << 1) ^ 0x1021) : (crc << 1);
                crc &= 0xFFFF;
            }
        }
        return crc;
    }

    public static byte[] encode(int type, int sequence, byte[] payload) {
        int length = payload == null ? 0 : payload.length;
        if (length > MAX_PAYLOAD) {
            throw new IllegalArgumentException("payload too long");
        }
        byte[] out = new byte[length + 9];
        out[0] = (byte) HEADER0;
        out[1] = (byte) HEADER1;
        out[2] = (byte) VERSION;
        out[3] = (byte) type;
        out[4] = (byte) length;
        out[5] = (byte) (sequence & 0xFF);
        out[6] = (byte) ((sequence >> 8) & 0xFF);
        if (length > 0) {
            System.arraycopy(payload, 0, out, 7, length);
        }
        int crc = crc16(out, 2, 5 + length);
        out[7 + length] = (byte) (crc & 0xFF);
        out[8 + length] = (byte) ((crc >> 8) & 0xFF);
        return out;
    }

    public static byte[] motionPayload(int leftPermille, int rightPermille) {
        byte[] p = new byte[4];
        p[0] = (byte) (leftPermille & 0xFF);
        p[1] = (byte) ((leftPermille >> 8) & 0xFF);
        p[2] = (byte) (rightPermille & 0xFF);
        p[3] = (byte) ((rightPermille >> 8) & 0xFF);
        return p;
    }

    public static byte[] servoPayload(int pulseUs) {
        byte[] p = new byte[2];
        p[0] = (byte) (pulseUs & 0xFF);
        p[1] = (byte) ((pulseUs >> 8) & 0xFF);
        return p;
    }

    /**
     * Feature bitmap from a VERSION reply payload (u24 at offset 9).  Short
     * replies from older firmware return 0 so callers keep gated queries off.
     */
    public static long versionFeatures(byte[] payload) {
        if (payload == null || payload.length < 12) {
            return 0;
        }
        return (payload[9] & 0xFFL)
                | ((payload[10] & 0xFFL) << 8)
                | ((payload[11] & 0xFFL) << 16);
    }

    /** True when a u24 feature bitmap advertises the given bit. */
    public static boolean hasFeature(long features, int bit) {
        return (features & (bit & 0xFFFFFFL)) != 0;
    }

    private static int readU8(byte[] data, int offset) {
        return data[offset] & 0xFF;
    }

    private static int readS8(byte[] data, int offset) {
        return data[offset];
    }

    private static int readU16(byte[] data, int offset) {
        return (data[offset] & 0xFF) | ((data[offset + 1] & 0xFF) << 8);
    }

    private static int readS16(byte[] data, int offset) {
        return (short) readU16(data, offset);
    }

    private static int readS32(byte[] data, int offset) {
        return (data[offset] & 0xFF)
                | ((data[offset + 1] & 0xFF) << 8)
                | ((data[offset + 2] & 0xFF) << 16)
                | (data[offset + 3] << 24);
    }

    private static long readU32(byte[] data, int offset) {
        return (readU16(data, offset) & 0xFFFFL)
                | ((readU16(data, offset + 2) & 0xFFFFL) << 16);
    }

    /** A decoded frame. */
    public static final class Frame {
        public final int type;
        public final int sequence;
        public final byte[] payload;

        Frame(int type, int sequence, byte[] payload) {
            this.type = type;
            this.sequence = sequence;
            this.payload = payload;
        }

        public int u8(int index) {
            return payload[index] & 0xFF;
        }

        public int s16(int index) {
            return (short) ((payload[index] & 0xFF) | ((payload[index + 1] & 0xFF) << 8));
        }

        public int u16(int index) {
            return (payload[index] & 0xFF) | ((payload[index + 1] & 0xFF) << 8);
        }

        public long u32(int index) {
            return ((long) u16(index)) | (((long) u16(index + 2)) << 16);
        }
    }

    /**
     * Decoded MOTOR_DIAG reply (0x8F, 64 bytes, layout 1, V1.5.4).
     *
     * Offsets 42/44 (setpoint rpm) are signed i16.  Decoding is pure JVM code
     * so every offset is covered by the host-side protocol tests.
     */
    public static final class MotorDiag {
        public final int layout;
        public final int flags;
        public final int owner;
        public final int lastDeny;
        public final int leftCmd;
        public final int rightCmd;
        public final int leftOut;
        public final int rightOut;
        public final int leftPwmCcr;
        public final int rightPwmCcr;
        public final int leftDir;
        public final int rightDir;
        public final int flags3;
        public final int linkStage;
        public final int leftRpm;
        public final int rightRpm;
        public final int leftEncDelta;
        public final int rightEncDelta;
        public final int leftEncTotal;
        public final int rightEncTotal;
        public final int leftStallMs;
        public final int rightStallMs;
        public final int sharedBudgetMs;
        public final int leftSetpointRpm;
        public final int rightSetpointRpm;
        public final int leftLoopOut;
        public final int rightLoopOut;
        public final int leftLoopIntegral;
        public final int rightLoopIntegral;
        public final int loopMaxRpm;
        public final int guardMode;

        private MotorDiag(byte[] p) {
            layout = readU8(p, 0);
            flags = readU8(p, 1);
            owner = readU8(p, 2);
            lastDeny = readU8(p, 3);
            leftCmd = readS16(p, 4);
            rightCmd = readS16(p, 6);
            leftOut = readS16(p, 8);
            rightOut = readS16(p, 10);
            leftPwmCcr = readU16(p, 12);
            rightPwmCcr = readU16(p, 14);
            leftDir = readS8(p, 16);
            rightDir = readS8(p, 17);
            flags3 = readU8(p, 18);
            linkStage = readU8(p, 19);
            leftRpm = readS16(p, 20);
            rightRpm = readS16(p, 22);
            leftEncDelta = readS16(p, 24);
            rightEncDelta = readS16(p, 26);
            leftEncTotal = readS32(p, 28);
            rightEncTotal = readS32(p, 32);
            leftStallMs = readU16(p, 36);
            rightStallMs = readU16(p, 38);
            sharedBudgetMs = readU16(p, 40);
            leftSetpointRpm = readS16(p, 42);
            rightSetpointRpm = readS16(p, 44);
            leftLoopOut = readS16(p, 46);
            rightLoopOut = readS16(p, 48);
            leftLoopIntegral = readS32(p, 50);
            rightLoopIntegral = readS32(p, 54);
            loopMaxRpm = readU16(p, 58);
            guardMode = readU8(p, 62);
        }

        public static MotorDiag decode(byte[] payload) {
            if (payload == null) {
                throw new IllegalArgumentException("MOTOR_DIAG payload is null");
            }
            if (payload.length != MOTOR_DIAG_BYTES) {
                throw new IllegalArgumentException("MOTOR_DIAG payload must be "
                        + MOTOR_DIAG_BYTES + " bytes, got " + payload.length);
            }
            int layout = readU8(payload, 0);
            if (layout != MOTOR_DIAG_LAYOUT) {
                throw new IllegalArgumentException("MOTOR_DIAG layout " + layout + " unsupported");
            }
            return new MotorDiag(payload);
        }

        public boolean motionPermitted() {
            return (flags & DIAG_FLAG_MOTION_PERMITTED) != 0;
        }

        public boolean motorEnabled() {
            return (flags & DIAG_FLAG_MOTOR_ENABLED) != 0;
        }

        public boolean k1Commanded() {
            return (flags & DIAG_FLAG_K1_CMD) != 0;
        }

        public boolean k2Commanded() {
            return (flags & DIAG_FLAG_K2_CMD) != 0;
        }

        public boolean speedLoopEnabled() {
            return (flags & DIAG_FLAG_SPEED_LOOP_ENABLED) != 0;
        }

        public boolean speedLoopEngaged() {
            return (flags & DIAG_FLAG_SPEED_LOOP_ENGAGED) != 0;
        }

        public boolean leftRpmValid() {
            return (flags & DIAG_FLAG_LEFT_RPM_VALID) != 0;
        }

        public boolean rightRpmValid() {
            return (flags & DIAG_FLAG_RIGHT_RPM_VALID) != 0;
        }

        public boolean guardTripped() {
            return (flags3 & DIAG_FLAGS3_GUARD_TRIPPED) != 0;
        }

        public boolean leftStall() {
            return (flags3 & DIAG_FLAGS3_LEFT_STALL) != 0;
        }

        public boolean rightStall() {
            return (flags3 & DIAG_FLAGS3_RIGHT_STALL) != 0;
        }

        public boolean leftBudget() {
            return (flags3 & DIAG_FLAGS3_LEFT_BUDGET) != 0;
        }

        public boolean rightBudget() {
            return (flags3 & DIAG_FLAGS3_RIGHT_BUDGET) != 0;
        }

        public boolean encoderReady() {
            return (flags3 & DIAG_FLAGS3_ENCODER_READY) != 0;
        }

        public boolean leftEncoderInvalid() {
            return (flags3 & DIAG_FLAGS3_LEFT_ENCODER_INVALID) != 0;
        }

        public boolean rightEncoderInvalid() {
            return (flags3 & DIAG_FLAGS3_RIGHT_ENCODER_INVALID) != 0;
        }
    }

    /**
     * Decoded BUILD_INFO reply (0x92, 16 bytes, layout 1, V1.5.4):
     * layout, length (0..12), NUL-padded ASCII full version (e.g. "1.5.4").
     */
    public static final class BuildInfo {
        public final int layout;
        public final String version;

        private BuildInfo(int layout, String version) {
            this.layout = layout;
            this.version = version;
        }

        public static BuildInfo decode(byte[] payload) {
            if (payload == null) {
                throw new IllegalArgumentException("BUILD_INFO payload is null");
            }
            if (payload.length != BUILD_INFO_BYTES) {
                throw new IllegalArgumentException("BUILD_INFO payload must be "
                        + BUILD_INFO_BYTES + " bytes, got " + payload.length);
            }
            int layout = readU8(payload, 0);
            if (layout != BUILD_INFO_LAYOUT) {
                throw new IllegalArgumentException("BUILD_INFO layout " + layout + " unsupported");
            }
            int length = readU8(payload, 1);
            if (length > BUILD_VERSION_MAX) {
                throw new IllegalArgumentException("BUILD_INFO version length " + length
                        + " exceeds " + BUILD_VERSION_MAX);
            }
            StringBuilder text = new StringBuilder(length);
            for (int i = 0; i < length; ++i) {
                int value = readU8(payload, 2 + i);
                if (value < 0x20 || value > 0x7E) {
                    throw new IllegalArgumentException("BUILD_INFO version byte " + i
                            + " is not printable ASCII: 0x" + Integer.toHexString(value));
                }
                text.append((char) value);
            }
            return new BuildInfo(layout, text.toString());
        }
    }

    /**
     * Decoded SYS_DIAG reply (0x93, 64 bytes, layout 1, V1.5.4.2): raw ADC,
     * computed/filtered voltage, ADC error counters, NVM load status and the
     * first fault. Read-only diagnostic data; never a scope measurement.
     */
    public static final class SysDiag {
        public final int layout;
        public final int flags;
        public final int flags2;
        public final int source;
        public final int state;
        public final int nvmLoadStatus;
        public final int rawBus;
        public final int rawKey;
        public final int timeoutCount;
        public final int overrunCount;
        public final int startErrorCount;
        public final int rankErrorCount;
        public final int gainMilli;
        public final int offsetMv;
        public final int computedMv;
        public final int filteredMv;
        public final long batteryAgeMs;
        public final long firstFault;
        public final long faults;
        public final int tripCount;
        public final long paramsRevision;
        public final int vbatMinMv;
        public final int vbatMaxMv;

        private SysDiag(byte[] p) {
            layout = readU8(p, 0);
            flags = readU8(p, 1);
            flags2 = readU8(p, 2);
            source = readU8(p, 3);
            state = readU8(p, 4);
            nvmLoadStatus = readU8(p, 5);
            rawBus = readU16(p, 8);
            rawKey = readU16(p, 10);
            timeoutCount = readU16(p, 12);
            overrunCount = readU16(p, 14);
            startErrorCount = readU16(p, 16);
            rankErrorCount = readU16(p, 18);
            gainMilli = readS32(p, 20);
            offsetMv = readS32(p, 24);
            computedMv = readS32(p, 28);
            filteredMv = readS32(p, 32);
            batteryAgeMs = readU32(p, 36);
            firstFault = readU32(p, 40);
            faults = readU32(p, 44);
            tripCount = readU16(p, 48);
            paramsRevision = readU32(p, 50);
            vbatMinMv = readU16(p, 54);
            vbatMaxMv = readU16(p, 58);
        }

        public static SysDiag decode(byte[] payload) {
            if (payload == null) {
                throw new IllegalArgumentException("SYS_DIAG payload is null");
            }
            if (payload.length != SYS_DIAG_BYTES) {
                throw new IllegalArgumentException("SYS_DIAG payload must be "
                        + SYS_DIAG_BYTES + " bytes, got " + payload.length);
            }
            int layout = readU8(payload, 0);
            if (layout != SYS_DIAG_LAYOUT) {
                throw new IllegalArgumentException("SYS_DIAG layout " + layout + " unsupported");
            }
            return new SysDiag(payload);
        }

        public boolean powerBad() { return (flags & 0x40) != 0; }
        public boolean powerStable() { return (flags & 0x20) != 0; }
        public boolean powerWait() { return (flags & 0x10) != 0; }
    }

    /**
     * Decoded STATUS reply.  Layout 2 is 48 bytes; the older 36-byte layout 1
     * still decodes, with the layout 2 fields (rpm, K1/K2, stall, flags2)
     * reported as zero/not present.  Lengths 36..47 keep the historical
     * "layout 1" treatment; shorter payloads are rejected.
     */
    public static final class Status {
        public final int layout;
        public final boolean layout2;
        public final int state;
        public final int owner;
        public final int flags;
        public final int leftCmd;
        public final int rightCmd;
        public final int leftOut;
        public final int rightOut;
        public final int servoUs;
        public final int batteryMv;
        public final long faults;
        public final long uptime;
        public final int rpmLeft;
        public final int rpmRight;
        public final int k1Mv;
        public final int k2Mv;
        public final int stallMs;
        public final int flags2;

        private Status(byte[] p) {
            layout = readU8(p, 0);
            state = readU8(p, 1);
            owner = readU8(p, 2);
            flags = readU8(p, 3);
            leftCmd = readS16(p, 4);
            rightCmd = readS16(p, 6);
            leftOut = readS16(p, 8);
            rightOut = readS16(p, 10);
            servoUs = readU16(p, 12);
            batteryMv = readU16(p, 16);
            faults = readU32(p, 20);
            uptime = readU32(p, 24);
            layout2 = p.length >= STATUS_BYTES;
            rpmLeft = layout2 ? readS16(p, 36) : 0;
            rpmRight = layout2 ? readS16(p, 38) : 0;
            k1Mv = layout2 ? readU16(p, 40) : 0;
            k2Mv = layout2 ? readU16(p, 42) : 0;
            stallMs = layout2 ? readU16(p, 44) : 0;
            flags2 = layout2 ? readU8(p, 46) : 0;
        }

        public static Status decode(byte[] payload) {
            if (payload == null || payload.length < STATUS_BYTES_V1) {
                throw new IllegalArgumentException("STATUS payload must be at least "
                        + STATUS_BYTES_V1 + " bytes");
            }
            return new Status(payload);
        }

        public boolean motionPermitted() {
            return (flags & FLAG_MOTION) != 0;
        }

        public boolean batteryValid() {
            return (flags & FLAG_BATTERY) != 0;
        }

        public boolean powerOn() {
            return (flags & FLAG_POWER) != 0;
        }

        public boolean estop() {
            return (flags2 & FLAG2_ESTOP) != 0;
        }

        public boolean reenablePending() {
            return (flags2 & FLAG2_REENABLE) != 0;
        }

        public boolean encoderReady() {
            return (flags2 & FLAG2_ENCODER) != 0;
        }

        public boolean speedLoop() {
            return (flags2 & FLAG2_SPEED_LOOP) != 0;
        }
    }

    /** Byte stream parser; feed() returns a frame when one completes, else null. */
    public static final class Parser {
        private final byte[] buffer = new byte[FRAME_MAX * 2];
        private int used;

        public Frame feed(byte value) {
            if (used == buffer.length) {
                used = 0;
            }
            buffer[used++] = value;
            while (used >= 2) {
                if ((buffer[0] & 0xFF) != HEADER0 || (buffer[1] & 0xFF) != HEADER1) {
                    shift(1);
                    continue;
                }
                if (used < 5) {
                    return null;
                }
                int length = buffer[4] & 0xFF;
                int total = length + 9;
                if ((buffer[2] & 0xFF) != VERSION || length > MAX_PAYLOAD) {
                    shift(1);
                    continue;
                }
                if (used < total) {
                    return null;
                }
                int expected = (buffer[total - 2] & 0xFF) | ((buffer[total - 1] & 0xFF) << 8);
                if (crc16(buffer, 2, (total - 2) - 2) != expected) {
                    shift(1);
                    continue;
                }
                byte[] payload = new byte[length];
                System.arraycopy(buffer, 7, payload, 0, length);
                int sequence = (buffer[5] & 0xFF) | ((buffer[6] & 0xFF) << 8);
                int type = buffer[3] & 0xFF;
                shift(total);
                return new Frame(type, sequence, payload);
            }
            return null;
        }

        private void shift(int count) {
            if (count >= used) {
                used = 0;
                return;
            }
            System.arraycopy(buffer, count, buffer, 0, used - count);
            used -= count;
        }
    }
}
