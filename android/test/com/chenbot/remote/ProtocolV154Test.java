package com.chenbot.remote;

import java.util.Arrays;

/**
 * Host-side (pure JVM) checks for the V1.5.4 Android protocol additions.
 *
 * Covers MOTOR_DIAG (0x8F, 64 B) and BUILD_INFO (0x92, 16 B) byte offsets,
 * wrong-length/layout rejection, feature bits 13/14, STATUS 36 B / 48 B
 * compatibility and the old/new command ids.
 *
 *   javac -encoding UTF-8 -d build\javatest src\com\chenbot\remote\Protocol.java test\com\chenbot\remote\ProtocolV154Test.java
 *   java -cp build\javatest com.chenbot.remote.ProtocolV154Test
 */
public final class ProtocolV154Test {

    private static int failures;

    private interface Decoder {
        void decode(byte[] payload);
    }

    public static void main(String[] args) {
        testCommandIds();
        testFeatureGating();
        testMotorDiag();
        testBuildInfo();
        testV1542SysDiag();
        testStatusLayouts();
        testNewCommandFrames();

        if (failures != 0) {
            System.out.println("FAILED " + failures);
            System.exit(1);
        }
        System.out.println("android V1.5.4.2 protocol tests ok "
                + "(SYS_DIAG/MOTOR_DIAG/BUILD_INFO/features/STATUS 36B-48B)");
    }

    private static void testCommandIds() {
        check("VERSION stays 0x10", Protocol.VERSION == 0x10);
        check("MAX_PAYLOAD stays 64", Protocol.MAX_PAYLOAD == 64);
        check("FRAME_MAX stays 73", Protocol.FRAME_MAX == 73);
        check("STATUS_BYTES stays 48", Protocol.STATUS_BYTES == 48);
        check("STATUS_BYTES_V1 stays 36", Protocol.STATUS_BYTES_V1 == 36);
        int[] ids = {
            Protocol.MSG_PING, Protocol.MSG_STATUS, Protocol.MSG_PARAM_GET,
            Protocol.MSG_PARAM_SET, Protocol.MSG_STOP, Protocol.MSG_ARM,
            Protocol.MSG_DISARM, Protocol.MSG_MOTION, Protocol.MSG_SERVO,
            Protocol.MSG_HEALTH, Protocol.MSG_VERSION, Protocol.MSG_FAULTS,
            Protocol.MSG_PARAM_SAVE, Protocol.MSG_MOTOR_DIAG, Protocol.MSG_BUILD_INFO,
            Protocol.MSG_STATUS_REPLY, Protocol.MSG_PARAM_REPLY,
            Protocol.MSG_MOTION_REPLY, Protocol.MSG_HEALTH_REPLY,
            Protocol.MSG_VERSION_REPLY, Protocol.MSG_FAULTS_REPLY,
            Protocol.MSG_MOTOR_DIAG_REPLY, Protocol.MSG_ACK, Protocol.MSG_NAK,
            Protocol.MSG_BUILD_INFO_REPLY
        };
        int[] expected = {
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C,
            0x0D, 0x0F, 0x12, 0x82, 0x83, 0x88, 0x8A, 0x8B, 0x8C, 0x8F, 0x90, 0x91, 0x92
        };
        for (int i = 0; i < ids.length; ++i) {
            check("command id #" + i + " == 0x" + Integer.toHexString(expected[i]),
                    ids[i] == expected[i]);
        }
        check("MOTOR_DIAG is 0x0F", Protocol.MSG_MOTOR_DIAG == 0x0F);
        check("MOTOR_DIAG_REPLY is 0x8F", Protocol.MSG_MOTOR_DIAG_REPLY == 0x8F);
        check("BUILD_INFO is 0x12", Protocol.MSG_BUILD_INFO == 0x12);
        check("BUILD_INFO_REPLY is 0x92", Protocol.MSG_BUILD_INFO_REPLY == 0x92);
        check("MOTOR_DIAG payload 64 B", Protocol.MOTOR_DIAG_BYTES == 64);
        check("MOTOR_DIAG layout 1", Protocol.MOTOR_DIAG_LAYOUT == 1);
        check("BUILD_INFO payload 16 B", Protocol.BUILD_INFO_BYTES == 16);
        check("BUILD_INFO layout 1", Protocol.BUILD_INFO_LAYOUT == 1);
        check("BUILD version string max 12", Protocol.BUILD_VERSION_MAX == 12);
        check("SYS_DIAG is 0x13", Protocol.MSG_SYS_DIAG == 0x13);
        check("SYS_DIAG_REPLY is 0x93", Protocol.MSG_SYS_DIAG_REPLY == 0x93);
        check("SYS_DIAG payload 64 B", Protocol.SYS_DIAG_BYTES == 64);
        check("SYS_DIAG layout 1", Protocol.SYS_DIAG_LAYOUT == 1);
    }

    private static void testFeatureGating() {
        check("FEATURE_MOTOR_DIAG == 0x2000", Protocol.FEATURE_MOTOR_DIAG == 0x2000);
        check("FEATURE_BUILD_INFO == 0x4000", Protocol.FEATURE_BUILD_INFO == 0x4000);
        check("FEATURE_SYS_DIAG == 0x8000", Protocol.FEATURE_SYS_DIAG == 0x8000);

        byte[] v153 = versionPayload(1, 5, 3, 0x001F37L);
        byte[] v154 = versionPayload(1, 5, 4, 0x007F37L);
        long f153 = Protocol.versionFeatures(v153);
        long f154 = Protocol.versionFeatures(v154);
        check("V1.5.3 RUN features 0x001F37", f153 == 0x001F37L);
        check("V1.5.4 RUN features 0x007F37", f154 == 0x007F37L);
        byte[] v1542 = versionPayload(1, 5, 4, 0x00FF37L);
        long f1542 = Protocol.versionFeatures(v1542);
        check("V1.5.4.2 RUN features 0x00FF37", f1542 == 0x00FF37L);
        check("V1.5.4.2 advertises SYS_DIAG",
                Protocol.hasFeature(f1542, Protocol.FEATURE_SYS_DIAG));
        check("V1.5.4 does not advertise SYS_DIAG",
                !Protocol.hasFeature(f154, Protocol.FEATURE_SYS_DIAG));
        check("V1.5.3 does not advertise MOTOR_DIAG",
                !Protocol.hasFeature(f153, Protocol.FEATURE_MOTOR_DIAG));
        check("V1.5.3 does not advertise BUILD_INFO",
                !Protocol.hasFeature(f153, Protocol.FEATURE_BUILD_INFO));
        check("V1.5.4 advertises MOTOR_DIAG",
                Protocol.hasFeature(f154, Protocol.FEATURE_MOTOR_DIAG));
        check("V1.5.4 advertises BUILD_INFO",
                Protocol.hasFeature(f154, Protocol.FEATURE_BUILD_INFO));
        check("V1.5.4 keeps ACTUATION/ENCODER/IWDG bits",
                Protocol.hasFeature(f154, Protocol.FEATURE_ACTUATION)
                        && Protocol.hasFeature(f154, Protocol.FEATURE_ENCODER)
                        && Protocol.hasFeature(f154, Protocol.FEATURE_IWDG));
        check("short VERSION payload has no features",
                Protocol.versionFeatures(new byte[9]) == 0);
        check("null VERSION payload has no features",
                Protocol.versionFeatures(null) == 0);
        check("VERSION reply header bytes",
                v154[0] == 1 && v154[1] == 5 && v154[2] == 4
                        && v154[3] == 3 && v154[4] == 0x10);
    }

    private static void testMotorDiag() {
        byte[] payload = motorDiagPayload();
        Protocol.MotorDiag d = Protocol.MotorDiag.decode(payload);
        check("layout", d.layout == 1);
        check("flags", d.flags == 0xFF);
        check("owner", d.owner == Protocol.OWNER_BLE);
        check("last_deny none", d.lastDeny == Protocol.DIAG_LAST_DENY_NONE);
        check("left_cmd offset 4", d.leftCmd == 300);
        check("right_cmd offset 6", d.rightCmd == -300);
        check("left_out offset 8", d.leftOut == 250);
        check("right_out offset 10", d.rightOut == -200);
        check("left_pwm_ccr offset 12", d.leftPwmCcr == 1000);
        check("right_pwm_ccr offset 14", d.rightPwmCcr == 750);
        check("left_dir offset 16", d.leftDir == 1);
        check("right_dir offset 17", d.rightDir == -1);
        check("flags3 offset 18", d.flags3 == 0xFF);
        check("link_stage offset 19", d.linkStage == Protocol.DIAG_LINK_STAGE_DEGRADED);
        check("left_rpm offset 20", d.leftRpm == 1234);
        check("right_rpm offset 22", d.rightRpm == -567);
        check("left_enc_delta offset 24", d.leftEncDelta == 12);
        check("right_enc_delta offset 26", d.rightEncDelta == -34);
        check("left_enc_total i32 offset 28", d.leftEncTotal == -2);
        check("right_enc_total i32 offset 32", d.rightEncTotal == 123456789);
        check("left_stall_ms offset 36", d.leftStallMs == 1500);
        check("right_stall_ms offset 38", d.rightStallMs == 2000);
        check("shared_budget_ms offset 40", d.sharedBudgetMs == 3500);
        check("left_setpoint_rpm i16 offset 42", d.leftSetpointRpm == -800);
        check("right_setpoint_rpm i16 offset 44", d.rightSetpointRpm == 900);
        check("left_loop_out offset 46", d.leftLoopOut == -150);
        check("right_loop_out offset 48", d.rightLoopOut == 175);
        check("left_loop_integral i32 offset 50", d.leftLoopIntegral == 50000);
        check("right_loop_integral i32 offset 54", d.rightLoopIntegral == -100);
        check("loop_max_rpm offset 58", d.loopMaxRpm == 3000);
        check("guard_mode offset 62", d.guardMode == Protocol.DIAG_GUARD_MODE_PER_WHEEL_AND_BUDGET);

        check("motion_permitted flag", d.motionPermitted());
        check("motor_enabled flag", d.motorEnabled());
        check("k1_cmd flag", d.k1Commanded());
        check("k2_cmd flag", d.k2Commanded());
        check("speed_loop_enabled flag", d.speedLoopEnabled());
        check("speed_loop_engaged flag", d.speedLoopEngaged());
        check("left_rpm_valid flag", d.leftRpmValid());
        check("right_rpm_valid flag", d.rightRpmValid());
        check("guard_tripped flag", d.guardTripped());
        check("left_stall flag", d.leftStall());
        check("right_stall flag", d.rightStall());
        check("left_budget flag", d.leftBudget());
        check("right_budget flag", d.rightBudget());
        check("encoder_ready flag", d.encoderReady());
        check("left_encoder_invalid flag", d.leftEncoderInvalid());
        check("right_encoder_invalid flag", d.rightEncoderInvalid());

        byte[] zero = new byte[64];
        zero[0] = 1;
        Protocol.MotorDiag z = Protocol.MotorDiag.decode(zero);
        check("zero payload fields", z.flags == 0 && z.owner == 0 && z.lastDeny == 0
                && z.leftPwmCcr == 0 && z.rightStallMs == 0 && z.guardMode == 0);
        check("zero payload booleans", !z.motionPermitted() && !z.motorEnabled()
                && !z.speedLoopEnabled() && !z.leftRpmValid() && !z.guardTripped()
                && !z.leftStall() && !z.encoderReady() && !z.leftEncoderInvalid());

        expectReject("reject MOTOR_DIAG 63 B", Protocol.MotorDiag::decode, new byte[63]);
        expectReject("reject MOTOR_DIAG 65 B", Protocol.MotorDiag::decode, new byte[65]);
        expectReject("reject MOTOR_DIAG 0 B", Protocol.MotorDiag::decode, new byte[0]);
        expectReject("reject MOTOR_DIAG 16 B", Protocol.MotorDiag::decode, new byte[16]);
        expectReject("reject MOTOR_DIAG null", Protocol.MotorDiag::decode, null);
        byte[] wrongLayout = motorDiagPayload();
        wrongLayout[0] = 2;
        expectReject("reject MOTOR_DIAG layout 2", Protocol.MotorDiag::decode, wrongLayout);
    }

    private static void testV1542SysDiag() {
        byte[] p = new byte[Protocol.SYS_DIAG_BYTES];
        p[0] = 1;
        p[1] = 0x53;                       /* analog/refresh/wait/bad */
        p[2] = 0x08;                       /* calibration ignored */
        p[3] = 6;                          /* uncalibrated */
        p[4] = 5;                          /* fault */
        p[5] = 2;                          /* legacy NVM */
        p[6] = 3;
        p[7] = 4;
        putU16(p, 8, 603);
        putU16(p, 10, 2000);
        putU16(p, 12, 1);
        putU16(p, 14, 2);
        putU16(p, 16, 3);
        putU16(p, 18, 4);
        putS32(p, 20, 8864);
        putS32(p, 24, 0);
        putS32(p, 28, 5350);
        putS32(p, 32, 5400);
        putU32(p, 36, 5);
        putU32(p, 40, 0x20L);
        putU32(p, 44, 0x20L);
        putU16(p, 48, 1);
        putU32(p, 50, 7);
        putU16(p, 54, 12000);
        putU16(p, 56, 17400);
        putU16(p, 58, 17400);
        Protocol.SysDiag d = Protocol.SysDiag.decode(p);
        check("sys layout", d.layout == 1);
        check("sys raw", d.rawBus == 603 && d.rawKey == 2000);
        check("sys gain/offset", d.gainMilli == 8864 && d.offsetMv == 0);
        check("sys computed/filtered", d.computedMv == 5350 && d.filteredMv == 5400);
        check("sys counters", d.timeoutCount == 1 && d.overrunCount == 2
                && d.startErrorCount == 3 && d.rankErrorCount == 4);
        check("sys nvm/first/fault", d.nvmLoadStatus == 2
                && d.firstFault == 0x20L && d.faults == 0x20L);
        check("sys power flags", d.powerBad() && !d.powerStable() && d.powerWait());
    }

    private static void testBuildInfo() {
        Protocol.BuildInfo b154 = Protocol.BuildInfo.decode(buildInfoPayload("1.5.4"));
        check("layout", b154.layout == 1);
        check("full version 1.5.4", "1.5.4".equals(b154.version));

        Protocol.BuildInfo bFuture = Protocol.BuildInfo.decode(buildInfoPayload("1.5.4.1"));
        check("full version 1.5.4.1 (future iteration)", "1.5.4.1".equals(bFuture.version));

        Protocol.BuildInfo b12 = Protocol.BuildInfo.decode(buildInfoPayload("1.5.4.1-beta"));
        check("12-char version accepted",
                "1.5.4.1-beta".equals(b12.version) && b12.version.length() == 12);

        Protocol.BuildInfo bEmpty = Protocol.BuildInfo.decode(buildInfoPayload(""));
        check("empty version accepted as empty string", bEmpty.version.isEmpty());

        byte[] padded = buildInfoPayload("1.5.4");
        for (int i = 7; i < 14; ++i) {
            padded[i] = (byte) 'X';
        }
        Protocol.BuildInfo bPadded = Protocol.BuildInfo.decode(padded);
        check("length byte bounds version, padding ignored",
                "1.5.4".equals(bPadded.version));

        expectReject("reject BUILD_INFO 15 B", Protocol.BuildInfo::decode, new byte[15]);
        expectReject("reject BUILD_INFO 17 B", Protocol.BuildInfo::decode, new byte[17]);
        expectReject("reject BUILD_INFO 0 B", Protocol.BuildInfo::decode, new byte[0]);
        expectReject("reject BUILD_INFO null", Protocol.BuildInfo::decode, null);
        byte[] wrongLayout = buildInfoPayload("1.5.4");
        wrongLayout[0] = 2;
        expectReject("reject BUILD_INFO layout 2", Protocol.BuildInfo::decode, wrongLayout);
        byte[] tooLong = new byte[16];
        tooLong[0] = 1;
        tooLong[1] = 13;
        expectReject("reject BUILD_INFO length 13", Protocol.BuildInfo::decode, tooLong);
        byte[] nonAscii = new byte[16];
        nonAscii[0] = 1;
        nonAscii[1] = 1;
        nonAscii[2] = (byte) 0x80;
        expectReject("reject BUILD_INFO non-ASCII", Protocol.BuildInfo::decode, nonAscii);
    }

    private static void testStatusLayouts() {
        Protocol.Status s36 = Protocol.Status.decode(statusPayload(false));
        check("36 B payload is layout 2? no", !s36.layout2 && s36.layout == 1);
        check("36 B state/owner/flags",
                s36.state == Protocol.STATE_REMOTE && s36.owner == Protocol.OWNER_BLE
                        && s36.flags == 0x1B);
        check("36 B left/right command offsets 4/6",
                s36.leftCmd == 120 && s36.rightCmd == -80);
        check("36 B left/right output offsets 8/10",
                s36.leftOut == 100 && s36.rightOut == -60);
        check("36 B servo/battery",
                s36.servoUs == 1500 && s36.batteryMv == 12100);
        check("36 B faults/uptime",
                s36.faults == 0x800L && s36.uptime == 3600);
        check("36 B has no layout 2 fields",
                s36.rpmLeft == 0 && s36.rpmRight == 0 && s36.k1Mv == 0
                        && s36.k2Mv == 0 && s36.stallMs == 0 && s36.flags2 == 0);
        check("36 B booleans",
                s36.batteryValid() && s36.powerOn() && s36.motionPermitted()
                        && !s36.estop() && !s36.encoderReady() && !s36.speedLoop());

        Protocol.Status s48 = Protocol.Status.decode(statusPayload(true));
        check("48 B payload is layout 2", s48.layout2 && s48.layout == 2);
        check("48 B left/right command offsets 4/6",
                s48.leftCmd == 120 && s48.rightCmd == -80);
        check("48 B rpm offsets 36/38",
                s48.rpmLeft == 310 && s48.rpmRight == -290);
        check("48 B K1/K2 absent sentinel",
                s48.k1Mv == Protocol.ABSENT_MV && s48.k2Mv == Protocol.ABSENT_MV);
        check("48 B stall_ms offset 44", s48.stallMs == 1750);
        check("48 B flags2 offset 46", s48.flags2 == 0x44);
        check("48 B flags2 encoder + speed loop bits",
                s48.encoderReady() && s48.speedLoop());
        check("48 B estop/reenable absent",
                !s48.estop() && !s48.reenablePending());
        check("48 B fault stall bit",
                (s48.faults & (1L << 11)) != 0);

        byte[] estop = statusPayload(true);
        estop[46] = (byte) (Protocol.FLAG2_ESTOP | Protocol.FLAG2_REENABLE);
        Protocol.Status se = Protocol.Status.decode(estop);
        check("48 B flags2 estop/reenable bits",
                se.estop() && se.reenablePending() && !se.encoderReady() && !se.speedLoop());

        expectReject("reject STATUS 35 B", Protocol.Status::decode, new byte[35]);
        expectReject("reject STATUS 0 B", Protocol.Status::decode, new byte[0]);
        expectReject("reject STATUS null", Protocol.Status::decode, null);
    }

    private static void testNewCommandFrames() {
        byte[] diagRequest = Protocol.encode(Protocol.MSG_MOTOR_DIAG, 0x1234, null);
        check("MOTOR_DIAG request is 9 B", diagRequest.length == 9);
        Protocol.Frame diagFrame = feed(new Protocol.Parser(), diagRequest);
        check("MOTOR_DIAG request parses",
                diagFrame != null && diagFrame.type == Protocol.MSG_MOTOR_DIAG
                        && diagFrame.sequence == 0x1234 && diagFrame.payload.length == 0);

        byte[] buildRequest = Protocol.encode(Protocol.MSG_BUILD_INFO, 0xABCD, new byte[0]);
        check("BUILD_INFO request is 9 B", buildRequest.length == 9);
        Protocol.Frame buildFrame = feed(new Protocol.Parser(), buildRequest);
        check("BUILD_INFO request parses",
                buildFrame != null && buildFrame.type == Protocol.MSG_BUILD_INFO
                        && buildFrame.sequence == 0xABCD && buildFrame.payload.length == 0);

        byte[] diagPayload = motorDiagPayload();
        byte[] diagReply = Protocol.encode(Protocol.MSG_MOTOR_DIAG_REPLY, 0x4321, diagPayload);
        check("MOTOR_DIAG reply hits FRAME_MAX (73 B)", diagReply.length == Protocol.FRAME_MAX);
        Protocol.Frame parsedDiag = feed(new Protocol.Parser(), diagReply);
        check("MOTOR_DIAG reply parses",
                parsedDiag != null && parsedDiag.type == Protocol.MSG_MOTOR_DIAG_REPLY
                        && parsedDiag.sequence == 0x4321
                        && Arrays.equals(parsedDiag.payload, diagPayload));
        if (parsedDiag != null) {
            Protocol.MotorDiag decoded = Protocol.MotorDiag.decode(parsedDiag.payload);
            check("MOTOR_DIAG reply decodes after framing",
                    decoded.leftPwmCcr == 1000 && decoded.rightStallMs == 2000
                            && decoded.leftSetpointRpm == -800);
        }

        byte[] buildPayload = buildInfoPayload("1.5.4.1");
        byte[] buildReply = Protocol.encode(Protocol.MSG_BUILD_INFO_REPLY, 0x4322, buildPayload);
        check("BUILD_INFO reply is 25 B", buildReply.length == 25);
        Protocol.Frame parsedBuild = feed(new Protocol.Parser(), buildReply);
        check("BUILD_INFO reply parses",
                parsedBuild != null && parsedBuild.type == Protocol.MSG_BUILD_INFO_REPLY
                        && parsedBuild.sequence == 0x4322
                        && Arrays.equals(parsedBuild.payload, buildPayload));
        if (parsedBuild != null) {
            check("BUILD_INFO reply decodes after framing",
                    "1.5.4.1".equals(Protocol.BuildInfo.decode(parsedBuild.payload).version));
        }

        byte[] versionReply = Protocol.encode(Protocol.MSG_VERSION_REPLY, 0x4323,
                versionPayload(1, 5, 4, 0x007F37L));
        Protocol.Frame parsedVersion = feed(new Protocol.Parser(), versionReply);
        check("VERSION reply parses",
                parsedVersion != null && parsedVersion.type == Protocol.MSG_VERSION_REPLY);
        if (parsedVersion != null) {
            long features = Protocol.versionFeatures(parsedVersion.payload);
            check("VERSION reply feature gates",
                    Protocol.hasFeature(features, Protocol.FEATURE_MOTOR_DIAG)
                            && Protocol.hasFeature(features, Protocol.FEATURE_BUILD_INFO));
        }
    }

    // ------------------------------------------------------------- util

    private static byte[] versionPayload(int major, int minor, int patch, long features) {
        byte[] p = new byte[12];
        p[0] = (byte) major;
        p[1] = (byte) minor;
        p[2] = (byte) patch;
        p[3] = 3;                 /* RUN */
        p[4] = (byte) Protocol.VERSION;
        p[9] = (byte) (features & 0xFF);
        p[10] = (byte) ((features >> 8) & 0xFF);
        p[11] = (byte) ((features >> 16) & 0xFF);
        return p;
    }

    private static byte[] motorDiagPayload() {
        byte[] p = new byte[64];
        p[0] = 1;                       /* layout 1 */
        p[1] = (byte) 0xFF;             /* all flags */
        p[2] = Protocol.OWNER_BLE;
        p[3] = (byte) Protocol.DIAG_LAST_DENY_NONE;
        putS16(p, 4, 300);
        putS16(p, 6, -300);
        putS16(p, 8, 250);
        putS16(p, 10, -200);
        putU16(p, 12, 1000);
        putU16(p, 14, 750);
        putS8(p, 16, 1);
        putS8(p, 17, -1);
        p[18] = (byte) 0xFF;            /* all flags3 */
        p[19] = Protocol.DIAG_LINK_STAGE_DEGRADED;
        putS16(p, 20, 1234);
        putS16(p, 22, -567);
        putS16(p, 24, 12);
        putS16(p, 26, -34);
        putS32(p, 28, -2);
        putS32(p, 32, 123456789);
        putU16(p, 36, 1500);
        putU16(p, 38, 2000);
        putU16(p, 40, 3500);
        putS16(p, 42, -800);            /* signed i16 per contract correction */
        putS16(p, 44, 900);             /* signed i16 per contract correction */
        putS16(p, 46, -150);
        putS16(p, 48, 175);
        putS32(p, 50, 50000);
        putS32(p, 54, -100);
        putU16(p, 58, 3000);
        /* bytes 60..61 reserved = 0 */
        p[62] = Protocol.DIAG_GUARD_MODE_PER_WHEEL_AND_BUDGET;
        /* byte 63 reserved = 0 */
        return p;
    }

    private static byte[] buildInfoPayload(String version) {
        byte[] p = new byte[16];
        p[0] = 1;                       /* layout 1 */
        p[1] = (byte) version.length();
        for (int i = 0; i < version.length(); ++i) {
            p[2 + i] = (byte) version.charAt(i);
        }
        return p;
    }

    private static byte[] statusPayload(boolean layout2) {
        byte[] p = new byte[layout2 ? 48 : 36];
        p[0] = (byte) (layout2 ? 2 : 1);
        p[1] = (byte) Protocol.STATE_REMOTE;
        p[2] = (byte) Protocol.OWNER_BLE;
        p[3] = (byte) (Protocol.FLAG_MOTION | Protocol.FLAG_BATTERY
                | Protocol.FLAG_POWER | Protocol.FLAG_BLE);
        putS16(p, 4, 120);
        putS16(p, 6, -80);
        putS16(p, 8, 100);
        putS16(p, 10, -60);
        putU16(p, 12, 1500);
        putS16(p, 14, -360);
        putU16(p, 16, 12100);
        putU16(p, 18, 0);
        putU32(p, 20, 0x800L);
        putU32(p, 24, 3600);
        putU16(p, 28, 100);
        putU16(p, 30, 1);
        putU16(p, 32, 800);
        p[34] = 1;
        p[35] = 5;
        if (layout2) {
            putS16(p, 36, 310);
            putS16(p, 38, -290);
            putU16(p, 40, Protocol.ABSENT_MV);
            putU16(p, 42, Protocol.ABSENT_MV);
            putU16(p, 44, 1750);
            p[46] = (byte) (Protocol.FLAG2_ENCODER | Protocol.FLAG2_SPEED_LOOP);
            p[47] = 0x1F;
        }
        return p;
    }

    private static Protocol.Frame feed(Protocol.Parser parser, byte[] bytes) {
        Protocol.Frame result = null;
        for (byte value : bytes) {
            Protocol.Frame candidate = parser.feed(value);
            if (candidate != null) {
                result = candidate;
            }
        }
        return result;
    }

    private static void expectReject(String what, Decoder decoder, byte[] payload) {
        try {
            decoder.decode(payload);
            check(what, false);
        } catch (IllegalArgumentException expected) {
            check(what, true);
        }
    }

    private static void putS8(byte[] b, int o, int v) {
        b[o] = (byte) v;
    }

    private static void putU16(byte[] b, int o, int v) {
        b[o] = (byte) (v & 0xFF);
        b[o + 1] = (byte) ((v >> 8) & 0xFF);
    }

    private static void putS16(byte[] b, int o, int v) {
        putU16(b, o, v & 0xFFFF);
    }

    private static void putS32(byte[] b, int o, int v) {
        b[o] = (byte) (v & 0xFF);
        b[o + 1] = (byte) ((v >> 8) & 0xFF);
        b[o + 2] = (byte) ((v >> 16) & 0xFF);
        b[o + 3] = (byte) ((v >> 24) & 0xFF);
    }

    private static void putU32(byte[] b, int o, long v) {
        b[o] = (byte) (v & 0xFF);
        b[o + 1] = (byte) ((v >> 8) & 0xFF);
        b[o + 2] = (byte) ((v >> 16) & 0xFF);
        b[o + 3] = (byte) ((v >> 24) & 0xFF);
    }

    private static void check(String what, boolean ok) {
        if (!ok) {
            ++failures;
            System.out.println("FAIL " + what);
        }
    }

    private ProtocolV154Test() {
    }
}
