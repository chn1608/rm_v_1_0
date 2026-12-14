package com.chenbot.remote;

/**
 * Host-side check (no Android runtime) for BLE heartbeat/ownership policy.
 *
 *   javac -encoding UTF-8 -d build/androidtest \
 *       android/src/com/chenbot/remote/Protocol.java \
 *       android/src/com/chenbot/remote/BleSessionPolicy.java \
 *       android/test/com/chenbot/remote/BleSessionPolicyTest.java
 *   java -cp build/androidtest com.chenbot.remote.BleSessionPolicyTest
 */
public final class BleSessionPolicyTest {

    private static int failures;

    public static void main(String[] args) {
        int timeout = BleSessionPolicy.FIRMWARE_DEFAULT_LINK_TIMEOUT_MS;
        check("status poll inside default link window",
                BleSessionPolicy.STATUS_POLL_MS < timeout);
        check("keepalive inside default link window",
                BleSessionPolicy.KEEPALIVE_MS < timeout);
        check("status poll leaves at least one missed-poll margin",
                BleSessionPolicy.STATUS_POLL_MS * 2 <= timeout);
        check("keepalive is the PC-style 100 ms cadence",
                BleSessionPolicy.KEEPALIVE_MS == 100);
        check("BLE remote is armed",
                BleSessionPolicy.armedByStatus(Protocol.OWNER_BLE, Protocol.STATE_REMOTE));
        check("PC remote is not BLE-armed",
                !BleSessionPolicy.armedByStatus(Protocol.OWNER_PC, Protocol.STATE_REMOTE));
        check("standby is not armed",
                !BleSessionPolicy.armedByStatus(Protocol.OWNER_BLE, Protocol.STATE_STANDBY));
        check("fault is not armed",
                !BleSessionPolicy.armedByStatus(Protocol.OWNER_BLE, Protocol.STATE_FAULT));
        check("PC owner is other",
                BleSessionPolicy.ownedByOther(Protocol.OWNER_PC));
        check("local owner is other",
                BleSessionPolicy.ownedByOther(Protocol.OWNER_LOCAL));
        check("none is not other",
                !BleSessionPolicy.ownedByOther(Protocol.OWNER_NONE));

        if (failures != 0) {
            System.out.println("FAILED " + failures);
            System.exit(1);
        }
        System.out.println("android BLE session policy ok (" + timeout + " ms window, "
                + BleSessionPolicy.STATUS_POLL_MS + " ms poll, "
                + BleSessionPolicy.KEEPALIVE_MS + " ms keepalive)");
    }

    private static void check(String what, boolean ok) {
        if (!ok) {
            ++failures;
            System.out.println("FAIL " + what);
        }
    }

    private BleSessionPolicyTest() {
    }
}
