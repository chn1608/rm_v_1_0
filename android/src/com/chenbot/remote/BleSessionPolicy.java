package com.chenbot.remote;

/**
 * Pure timing / ownership rules shared by the Android UI and host-side tests.
 *
 * Firmware V1.5.3 treats a BLE owner as linked while the last valid
 * application frame is inside link_timeout_ms (default 500 ms).  An Android
 * status poll at 500 ms sits exactly on that edge, so ble_link flapped and the
 * ARM session was disarmed between polls.  Keep both the status poll and the
 * armed heartbeat comfortably inside the default timeout.  The actual
 * link_timeout_ms parameter can only be confirmed on the vehicle.
 */
public final class BleSessionPolicy {

    public static final int FIRMWARE_DEFAULT_LINK_TIMEOUT_MS = 500;
    public static final int STATUS_POLL_MS = 200;
    public static final int KEEPALIVE_MS = 100;

    /** The BLE client owns the session only in REMOTE with owner BLE. */
    public static boolean armedByStatus(int owner, int state) {
        return owner == Protocol.OWNER_BLE && state == Protocol.STATE_REMOTE;
    }

    /** PC/local owner cannot be driven by this BLE client; DISARM is still allowed. */
    public static boolean ownedByOther(int owner) {
        return owner == Protocol.OWNER_PC || owner == Protocol.OWNER_LOCAL;
    }

    private BleSessionPolicy() {
    }
}
