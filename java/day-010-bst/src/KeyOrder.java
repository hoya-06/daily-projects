/**
 * Day 10 — key order across Python, Java and C: Unicode code-point order.
 *
 * <p>Python compares {@code str} by code point and C compares UTF-8 bytes
 * (UTF-8 preserves code-point order); Java's {@code String.compareTo}
 * compares UTF-16 code units, which puts supplementary characters such as
 * emoji (surrogate pairs starting with 0xD800..0xDBFF) <em>below</em> BMP
 * characters from U+E000 upward. Comparing code points explicitly keeps the
 * three implementations in agreement.
 */
public final class KeyOrder {

    private KeyOrder() {
        // utility class
    }

    /** Compares two keys in Unicode code-point order: -1, 0 or 1. */
    public static int compare(String left, String right) {
        int i = 0;
        int j = 0;
        int leftLength = left.length();
        int rightLength = right.length();
        while (i < leftLength && j < rightLength) {
            int a = left.codePointAt(i);
            int b = right.codePointAt(j);
            if (a != b) {
                return Integer.compare(a, b);
            }
            i += Character.charCount(a);
            j += Character.charCount(b);
        }
        return Integer.compare(leftLength - i, rightLength - j);
    }
}
