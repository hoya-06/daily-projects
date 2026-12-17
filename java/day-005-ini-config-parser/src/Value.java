/**
 * Day 5 — one configuration value: its type and the text that was written.
 *
 * <p>Typing is lexical: nothing is converted and nothing is rounded, so a
 * number keeps the digits it was written with. A quoted value is always a
 * string, and a bare value becomes a boolean, an integer or a decimal only when
 * it is exactly one of those literals. Text that merely starts like a number
 * ({@code 8kb}, {@code 007}) stays a string.
 */
public final class Value {

    /** The four kinds, in the fixed order the reports print them. */
    public enum Kind {
        INTEGER("integer"),
        DECIMAL("decimal"),
        BOOLEAN("boolean"),
        STRING("string");

        private final String label;

        Kind(String label) {
            this.label = label;
        }

        /** The name this kind is reported under. */
        public String label() {
            return label;
        }
    }

    private final Kind kind;
    private final String text;

    private Value(Kind kind, String text) {
        this.kind = kind;
        this.text = text;
    }

    public Kind kind() {
        return kind;
    }

    public String text() {
        return text;
    }

    /** Wraps quoted text, which is always a string whatever it looks like. */
    public static Value string(String text) {
        return new Value(Kind.STRING, text);
    }

    /** Types a bare value and wraps it, or returns it as a string. */
    public static Value infer(String text) {
        if (text.equals("true") || text.equals("false")) {
            return new Value(Kind.BOOLEAN, text);
        }
        if (isIntegerLiteral(text)) {
            return new Value(Kind.INTEGER, text);
        }
        if (isDecimalLiteral(text)) {
            return new Value(Kind.DECIMAL, text);
        }
        return new Value(Kind.STRING, text);
    }

    /** Whether {@code text} is {@code -?} then {@code 0} or {@code [1-9][0-9]*}. */
    public static boolean isIntegerLiteral(String text) {
        return isUnsignedInteger(unsignedPart(text));
    }

    /**
     * Whether {@code text} is an integer part, a point, and at least one digit.
     *
     * <p>A decimal needs digits on both sides of the point and never an
     * exponent, so {@code 1.5} and {@code -0.25} are decimals while {@code .5},
     * {@code 1.} and {@code 1e3} are strings.
     */
    public static boolean isDecimalLiteral(String text) {
        String unsigned = unsignedPart(text);
        int point = unsigned.indexOf('.');
        if (point < 0) {
            return false;
        }
        return isUnsignedInteger(unsigned.substring(0, point))
                && isDigits(unsigned.substring(point + 1));
    }

    private static String unsignedPart(String text) {
        if (!text.isEmpty() && (text.charAt(0) == '+' || text.charAt(0) == '-')) {
            return text.substring(1);
        }
        return text;
    }

    private static boolean isUnsignedInteger(String text) {
        if (text.equals("0")) {
            return true;
        }
        if (text.isEmpty() || text.charAt(0) < '1' || text.charAt(0) > '9') {
            return false;
        }
        return isDigits(text);
    }

    private static boolean isDigits(String text) {
        if (text.isEmpty()) {
            return false;
        }
        for (int index = 0; index < text.length(); index++) {
            char character = text.charAt(index);
            if (character < '0' || character > '9') {
                return false;
            }
        }
        return true;
    }
}
