/**
 * Day 3 — exact numbers: reading them, and printing them back.
 *
 * <p>CSV numbers are held as scaled {@code long}s rather than as
 * {@code double}s. That is what makes the three implementations of this day
 * print identical digits: {@code 0.1 + 0.2} is {@code 0.30000000000000004} as
 * a double and {@code 0.3} as a scaled integer, and only one of those belongs
 * in a report.
 *
 * <p>A value is accepted when it is an integer, or a decimal with at most six
 * fraction digits, with a magnitude of at most {@link #MAX_MAGNITUDE}. Anything
 * else — exponents, thousands separators, surrounding spaces, {@code 1,5} — is
 * not a number for this program, and a column containing one becomes text.
 */
public final class Numbers {

    /** Fraction digits kept for a decimal value: one unit is 1e-6. */
    public static final int SCALE = 1_000_000;

    /** Fraction digits a written decimal may have. */
    public static final int FRACTION_DIGITS = 6;

    /** Largest magnitude a numeric value may have. */
    public static final long MAX_MAGNITUDE = 1_000_000_000_000L;

    /** Largest magnitude a scaled value may have, in units of 1e-6. */
    public static final long MAX_UNITS = MAX_MAGNITUDE * SCALE;

    private Numbers() {
        // utility class
    }

    /**
     * Returns the value of {@code text} as an integer, or null when it is not one.
     *
     * <p>Only the ten ASCII digits count: {@code Character.isDigit} would also
     * accept Arabic-Indic and fullwidth digits, which the Python and C versions
     * read differently.
     */
    public static Long parseInteger(String text) {
        NumberParts parts = splitSign(text);
        if (!isAsciiDigits(parts.body())) {
            return null;
        }
        String significant = stripLeadingZeros(parts.body());
        if (significant.length() > 13) {
            return null; // more digits than 10^12 has, whatever the leading zeros said
        }
        long value = significant.isEmpty() ? 0 : Long.parseLong(significant);
        if (value > MAX_MAGNITUDE) {
            return null;
        }
        return parts.negative() ? -value : value;
    }

    /**
     * Returns the value of {@code text} in units of 1e-6, or null when it is not
     * a number.
     *
     * <p>Accepted shapes: {@code 12}, {@code -3.5}, {@code +0.125}, {@code .5}.
     * A trailing point ({@code 1.}) and an exponent ({@code 1e3}) are rejected —
     * the first is a typo more often than a number, the second cannot be held
     * exactly.
     */
    public static Long parseDecimal(String text) {
        NumberParts parts = splitSign(text);
        String body = parts.body();
        String whole;
        String fraction;
        int dot = body.indexOf('.');
        if (dot < 0) {
            if (!isAsciiDigits(body)) {
                return null;
            }
            whole = body;
            fraction = "";
        } else {
            whole = body.substring(0, dot);
            fraction = body.substring(dot + 1);
            if (!isAsciiDigits(fraction) || fraction.length() > FRACTION_DIGITS) {
                return null;
            }
            if (!whole.isEmpty() && !isAsciiDigits(whole)) {
                return null;
            }
        }

        String significant = stripLeadingZeros(whole);
        if (significant.length() > 13) {
            return null;
        }
        long wholeValue = significant.isEmpty() ? 0 : Long.parseLong(significant);
        if (wholeValue > MAX_MAGNITUDE) {
            return null;
        }
        long units = wholeValue * SCALE + fractionUnits(fraction);
        if (units > MAX_UNITS) {
            return null;
        }
        return parts.negative() ? -units : units;
    }

    /** Renders a stored value: plain digits for an integer column, a trimmed
     * decimal for a decimal column ({@code 41.5}, {@code 99}, {@code -0.25}). */
    public static String formatValue(long units, boolean decimal) {
        return decimal ? formatScaled(units) : Long.toString(units);
    }

    /** Renders a scaled value without trailing fraction zeros. */
    public static String formatScaled(long units) {
        StringBuilder out = new StringBuilder();
        if (units < 0) {
            out.append('-');
        }
        long magnitude = Math.abs(units);
        out.append(magnitude / SCALE);
        long fraction = magnitude % SCALE;
        if (fraction != 0) {
            String digits = zeroPad(fraction, FRACTION_DIGITS);
            int end = digits.length();
            while (end > 0 && digits.charAt(end - 1) == '0') {
                end--;
            }
            out.append('.').append(digits, 0, end);
        }
        return out.toString();
    }

    /** Renders a mean as a fixed two-place decimal ({@code 4.50}, {@code -0.13}). */
    public static String formatHundredths(long hundredths) {
        StringBuilder out = new StringBuilder();
        if (hundredths < 0) {
            out.append('-');
        }
        long magnitude = Math.abs(hundredths);
        out.append(magnitude / 100).append('.').append(zeroPad(magnitude % 100, 2));
        return out.toString();
    }

    /**
     * {@code numerator / denominator} rounded to the nearest integer, halves away
     * from zero — the rounding a reader expects of a reported mean.
     */
    public static long roundHalfAway(long numerator, long denominator) {
        long quotient = numerator / denominator; // Java truncates toward zero
        long remainder = numerator - quotient * denominator;
        long magnitude = Math.abs(remainder);
        if (2 * magnitude >= denominator) {
            quotient += numerator > 0 ? 1 : -1;
        }
        return quotient;
    }

    /**
     * The mean of {@code count} values, in hundredths, rounded half away from
     * zero.
     *
     * <p>For an integer column the mean is {@code total / count}; for a decimal
     * column it is {@code total / count} in units of 1e-6. Both are reduced to
     * hundredths with integer arithmetic only, so no rounding error creeps in.
     */
    public static long meanHundredths(long total, long count, boolean decimal) {
        if (decimal) {
            return roundHalfAway(total, count * (SCALE / 100));
        }
        long whole = total / count;
        long remainder = total - whole * count;
        return whole * 100 + roundHalfAway(remainder * 100, count);
    }

    /** True when {@code text} is a non-empty run of the ten ASCII digits. */
    public static boolean isAsciiDigits(String text) {
        if (text.isEmpty()) {
            return false;
        }
        for (int index = 0; index < text.length(); index++) {
            char ch = text.charAt(index);
            if (ch < '0' || ch > '9') {
                return false;
            }
        }
        return true;
    }

    private static String stripLeadingZeros(String text) {
        int start = 0;
        while (start < text.length() && text.charAt(start) == '0') {
            start++;
        }
        return text.substring(start);
    }

    private static long fractionUnits(String fraction) {
        if (fraction.isEmpty()) {
            return 0;
        }
        StringBuilder padded = new StringBuilder(fraction);
        while (padded.length() < FRACTION_DIGITS) {
            padded.append('0');
        }
        return Long.parseLong(padded.toString());
    }

    private static String zeroPad(long value, int width) {
        String digits = Long.toString(value);
        StringBuilder out = new StringBuilder();
        for (int index = digits.length(); index < width; index++) {
            out.append('0');
        }
        return out.append(digits).toString();
    }

    private static NumberParts splitSign(String text) {
        if (!text.isEmpty() && (text.charAt(0) == '+' || text.charAt(0) == '-')) {
            return new NumberParts(text.charAt(0) == '-', text.substring(1));
        }
        return new NumberParts(false, text);
    }

    /** A number without its sign, and whether the sign was a minus. */
    private record NumberParts(boolean negative, String body) {
    }
}
