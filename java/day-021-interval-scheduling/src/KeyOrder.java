/**
 * Day 021 — comparing interval names in Unicode code-point order.
 *
 * <p>{@code String.compareTo} compares UTF-16 code units, which would put an
 * emoji (a surrogate pair starting at U+D800–U+DBFF) below U+E000 even though
 * its code point U+1F44B is above U+E000. Comparing decoded code points one
 * at a time gives the same order as Python's {@code str} and C's UTF-8 byte
 * comparison, so all three languages keep the catalog and every sort in the
 * same order.
 */
public final class KeyOrder {

    private KeyOrder() {
        // utility class
    }

    /** Compares two names in Unicode code-point order: -1, 0 or 1. */
    public static int compare(String left, String right) {
        int leftIndex = 0;
        int rightIndex = 0;
        int leftLength = left.length();
        int rightLength = right.length();
        while (leftIndex < leftLength && rightIndex < rightLength) {
            int leftCodePoint = left.codePointAt(leftIndex);
            int rightCodePoint = right.codePointAt(rightIndex);
            if (leftCodePoint != rightCodePoint) {
                return leftCodePoint < rightCodePoint ? -1 : 1;
            }
            leftIndex += Character.charCount(leftCodePoint);
            rightIndex += Character.charCount(rightCodePoint);
        }
        if (leftIndex < leftLength) {
            return 1;
        }
        if (rightIndex < rightLength) {
            return -1;
        }
        return 0;
    }

    /** Length of {@code text} in code points. */
    public static int codePointLength(String text) {
        return text.codePointCount(0, text.length());
    }
}
