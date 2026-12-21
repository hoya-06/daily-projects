import java.nio.charset.StandardCharsets;

/**
 * Day 9 — FNV-1a 64-bit hashing over the UTF-8 bytes of a key.
 *
 * <p>The same hash function and the same 64-bit wraparound arithmetic are
 * written out in the Python and C versions, so the bucket layouts match
 * across all three languages. The table capacity is always a power of two, so
 * the home index of a key is {@code hash & (capacity - 1)}.
 */
public final class Hashing {

    /** FNV-1a 64-bit offset basis. */
    public static final long FNV_OFFSET_BASIS = 0xcbf29ce484222325L;

    /** FNV-1a 64-bit prime. */
    public static final long FNV_PRIME = 0x100000001b3L;

    private Hashing() {
        // utility class
    }

    /** Returns the 64-bit FNV-1a hash of {@code key}'s UTF-8 bytes. */
    public static long fnv1a64(String key) {
        long hash = FNV_OFFSET_BASIS;
        for (byte b : key.getBytes(StandardCharsets.UTF_8)) {
            hash ^= (b & 0xffL);
            hash *= FNV_PRIME;
        }
        return hash;
    }

    /** Formats a 64-bit hash as 16 lowercase hexadecimal digits. */
    public static String formatHash(long hash) {
        char[] out = new char[16];
        long value = hash;
        for (int i = 15; i >= 0; i--) {
            int digit = (int) (value & 0xfL);
            out[i] = (char) (digit < 10 ? '0' + digit : 'a' + digit - 10);
            value >>>= 4;
        }
        return new String(out);
    }

    /**
     * Compares two strings in Unicode code-point order, which is the order
     * Python's string comparison and C's byte-wise UTF-8 comparison use.
     */
    public static int compareCodePoints(String a, String b) {
        int i = 0;
        int j = 0;
        while (i < a.length() && j < b.length()) {
            int ca = a.codePointAt(i);
            int cb = b.codePointAt(j);
            if (ca != cb) {
                return Integer.compare(ca, cb);
            }
            i += Character.charCount(ca);
            j += Character.charCount(cb);
        }
        if (i < a.length()) {
            return 1;
        }
        if (j < b.length()) {
            return -1;
        }
        return 0;
    }
}
