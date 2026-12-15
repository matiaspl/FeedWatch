// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.ndi;

import java.nio.ByteBuffer;

final class AnnexB {
    // Normalize three- and four-byte prefixes. AVC uses separate SPS/PPS buffers.
    static byte[][] config(boolean hevc, ByteBuffer extra, ByteBuffer data) {
        byte[][] sets = new byte[hevc ? 3 : 2][];
        parse(hevc, extra, sets);
        parse(hevc, data, sets);
        for (byte[] part : sets) if (part == null) return null;
        if (!hevc) return sets;
        ByteBuffer csd = ByteBuffer.allocate(sets[0].length + sets[1].length + sets[2].length);
        for (byte[] part : sets) csd.put(part);
        return new byte[][]{csd.array()};
    }

    private static void parse(boolean hevc, ByteBuffer data, byte[][] sets) {
        if (data == null) return;
        int start = -1, zeros = 0;
        for (int i = data.position(); i <= data.limit(); i++) {
            boolean end = i == data.limit();
            int b = end ? -1 : data.get(i) & 255;
            if (end || (zeros >= 2 && b == 1)) {
                if (start >= 0 && start < i - zeros) {
                    int header = data.get(start) & 255;
                    int index = hevc ? ((header >> 1) & 63) - 32 : (header & 31) - 7;
                    if (index >= 0 && index < sets.length) {
                        int len = i - zeros - start;
                        byte[] part = new byte[4 + len];
                        part[3] = 1;
                        ByteBuffer slice = data.duplicate();
                        slice.position(start);
                        slice.get(part, 4, len);
                        sets[index] = part;
                    }
                    if (hevc ? ((header >> 1) & 63) < 32 : (header & 31) == 5) return;
                }
                start = i + 1;
            }
            zeros = b == 0 ? zeros + 1 : 0;
        }
    }
}
