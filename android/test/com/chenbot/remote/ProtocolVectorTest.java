package com.chenbot.remote;

import java.io.BufferedReader;
import java.io.FileReader;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

/**
 * Cross-end protocol check for the Android implementation.
 *
 * Runs on a desktop JVM (no emulator, no Android SDK needed) and validates
 * {@link Protocol} against the same byte vector file the C tests and the Python
 * tool use: pc_host/vectors.txt. That is what makes "three-end consistency" an
 * executed check instead of a claim.
 *
 *   javac -d build android/src/com/chenbot/remote/Protocol.java \
 *         android/test/com/chenbot/remote/ProtocolVectorTest.java
 *   java -cp build com.chenbot.remote.ProtocolVectorTest pc_host/vectors.txt
 */
public final class ProtocolVectorTest {

    private static int failures;

    public static void main(String[] args) throws IOException {
        String path = args.length > 0 ? args[0] : "pc_host/vectors.txt";
        List<String[]> rows = new ArrayList<>();
        try (BufferedReader reader = new BufferedReader(new FileReader(path))) {
            String line;
            while ((line = reader.readLine()) != null) {
                line = line.trim();
                if (line.isEmpty() || line.startsWith("#")) {
                    continue;
                }
                rows.add(line.split("\\s+"));
            }
        }
        if (rows.isEmpty()) {
            throw new IllegalStateException("no vectors in " + path);
        }

        for (String[] row : rows) {
            int kind = Integer.parseInt(row[0], 16);
            int sequence = Integer.parseInt(row[1], 16);
            byte[] payload = row[2].equals("-") ? new byte[0] : hex(row[2]);
            byte[] expected = hex(row[3]);
            byte[] encoded = Protocol.encode(kind, sequence, payload);

            check("encode " + row[0] + "/" + row[1], java.util.Arrays.equals(expected, encoded));

            /* Byte-at-a-time parse must reassemble exactly one frame. */
            Protocol.Parser parser = new Protocol.Parser();
            Protocol.Frame frame = null;
            int produced = 0;
            for (byte value : expected) {
                Protocol.Frame candidate = parser.feed(value);
                if (candidate != null) {
                    frame = candidate;
                    ++produced;
                }
            }
            check("parse " + row[0], produced == 1 && frame != null);
            if (frame != null) {
                check("kind " + row[0], frame.type == kind);
                check("sequence " + row[1], frame.sequence == sequence);
                check("payload " + row[0], java.util.Arrays.equals(frame.payload, payload));
            }

            /* A flipped CRC must be rejected, not delivered. */
            byte[] broken = expected.clone();
            broken[broken.length - 1] ^= (byte) 0xFF;
            Protocol.Parser reject = new Protocol.Parser();
            boolean delivered = false;
            for (byte value : broken) {
                if (reject.feed(value) != null) {
                    delivered = true;
                }
            }
            check("reject " + row[0], !delivered);
        }

        /* Status payload length contract used by the UI. */
        check("status bytes", Protocol.STATUS_BYTES == 48 && Protocol.STATUS_BYTES_V1 == 36);

        if (failures != 0) {
            System.out.println("FAILED " + failures);
            System.exit(1);
        }
        System.out.println("android protocol vectors ok (" + rows.size() + " vectors)");
    }

    private static void check(String what, boolean ok) {
        if (!ok) {
            ++failures;
            System.out.println("FAIL " + what);
        }
    }

    private static byte[] hex(String text) {
        byte[] out = new byte[text.length() / 2];
        for (int i = 0; i < out.length; ++i) {
            out[i] = (byte) Integer.parseInt(text.substring(i * 2, i * 2 + 2), 16);
        }
        return out;
    }

    private ProtocolVectorTest() {
    }
}
