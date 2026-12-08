package mcprotocol.physrec;

/** Splits a PLAY frame (VarInt id + body) into the trace fields. */
final class Wire {
    record Frame(int id, byte[] bytes, int payloadOffset) {
        String payloadHex() {
            int size = bytes.length - payloadOffset;
            if (size == 0) {
                return "-";
            }
            StringBuilder s = new StringBuilder(size * 2);
            for (int i = payloadOffset; i < bytes.length; i++) {
                s.append(Character.forDigit((bytes[i] >> 4) & 0xF, 16));
                s.append(Character.forDigit(bytes[i] & 0xF, 16));
            }
            return s.toString();
        }
    }

    private Wire() {
    }

    static Frame split(byte[] bytes) {
        int id = 0;
        int shift = 0;
        int offset = 0;
        while (true) {
            if (offset >= bytes.length || shift > 28) {
                throw new IllegalArgumentException("bad packet id VarInt");
            }
            int b = bytes[offset++] & 0xFF;
            id |= (b & 0x7F) << shift;
            if ((b & 0x80) == 0) {
                break;
            }
            shift += 7;
        }
        return new Frame(id, bytes, offset);
    }
}
