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

    public static final int MSG_STATUS_REPLY = 0x82;
    public static final int MSG_PARAM_REPLY = 0x83;
    public static final int MSG_MOTION_REPLY = 0x88;
    public static final int MSG_HEALTH_REPLY = 0x8A;
    public static final int MSG_VERSION_REPLY = 0x8B;
    public static final int MSG_FAULTS_REPLY = 0x8C;
    public static final int MSG_ACK = 0x90;
    public static final int MSG_NAK = 0x91;

    /* Status payload layout 2 (V1.5.0) is 48 bytes. A firmware that still sends
     * the 36 byte layout 1 must decode, so only the fields past byte 35 are
     * "unknown" in that case. */
    public static final int STATUS_BYTES = 48;
    public static final int STATUS_BYTES_V1 = 36;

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
