/**
 * Day 4 — comparing JSON number literals exactly.
 *
 * <p>JSON numbers are held as the text that was written, so the summary's
 * minimum and maximum cannot be decided by converting to {@code double}:
 * {@code 1e400} overflows, and two literals that differ in the 17th digit
 * collapse to the same double.
 *
 * <p>Each literal is decomposed into {@code sign × digits × 10^exponent}:
 * digits have no leading and no trailing zeros, and the scale (the position of
 * the first digit, {@code len(digits) + exponent}) is kept as an
 * arbitrary-precision signed decimal string built by adding the small offset
 * {@code len(digits) - len(fraction) + trailing} to the literal exponent. A
 * hundred-digit exponent compares as correctly as {@code 1e3}, and the same
 * string arithmetic is written in Python and C.
 */
public final class Numbers {

    /** A signed decimal integer: sign is -1, 0 or 1; digits is "" when zero. */
    public record SignedDecimal(int sign, String digits) {
    }

    /** The pieces of one number literal; scale is the position of its first digit. */
    public record Decomposed(int sign, String digits, SignedDecimal scale) {
    }

    private Numbers() {
        // utility class
    }

    static String stripLeadingZeros(String digits) {
        int index = 0;
        while (index < digits.length() && digits.charAt(index) == '0') {
            index++;
        }
        return digits.substring(index);
    }

    static int compareUnsigned(String a, String b) {
        if (a.length() != b.length()) {
            return a.length() < b.length() ? -1 : 1;
        }
        int order = a.compareTo(b);
        return order == 0 ? 0 : (order < 0 ? -1 : 1);
    }

    static String addUnsigned(String a, String b) {
        int i = a.length() - 1;
        int j = b.length() - 1;
        int carry = 0;
        StringBuilder out = new StringBuilder();
        while (i >= 0 || j >= 0 || carry != 0) {
            int total = carry;
            if (i >= 0) {
                total += a.charAt(i) - '0';
                i--;
            }
            if (j >= 0) {
                total += b.charAt(j) - '0';
                j--;
            }
            out.append((char) ('0' + total % 10));
            carry = total / 10;
        }
        String result = stripLeadingZeros(out.reverse().toString());
        return result.isEmpty() ? "0" : result;
    }

    static String subtractUnsigned(String a, String b) {
        int i = a.length() - 1;
        int j = b.length() - 1;
        int borrow = 0;
        StringBuilder out = new StringBuilder();
        while (i >= 0) {
            int digit = (a.charAt(i) - '0') - borrow;
            if (j >= 0) {
                digit -= b.charAt(j) - '0';
                j--;
            }
            if (digit < 0) {
                digit += 10;
                borrow = 1;
            } else {
                borrow = 0;
            }
            out.append((char) ('0' + digit));
            i--;
        }
        String result = stripLeadingZeros(out.reverse().toString());
        return result.isEmpty() ? "0" : result;
    }

    static SignedDecimal normalize(int sign, String digits) {
        String stripped = stripLeadingZeros(digits);
        if (stripped.isEmpty()) {
            return new SignedDecimal(0, "");
        }
        return new SignedDecimal(sign, stripped);
    }

    static SignedDecimal signedAdd(SignedDecimal a, SignedDecimal b) {
        if (a.sign() == 0) {
            return b;
        }
        if (b.sign() == 0) {
            return a;
        }
        if (a.sign() == b.sign()) {
            return normalize(a.sign(), addUnsigned(a.digits(), b.digits()));
        }
        int order = compareUnsigned(a.digits(), b.digits());
        if (order == 0) {
            return new SignedDecimal(0, "");
        }
        if (order > 0) {
            return normalize(a.sign(), subtractUnsigned(a.digits(), b.digits()));
        }
        return normalize(b.sign(), subtractUnsigned(b.digits(), a.digits()));
    }

    static SignedDecimal signedFromInt(long value) {
        if (value == 0) {
            return new SignedDecimal(0, "");
        }
        return normalize(value > 0 ? 1 : -1, Long.toString(Math.abs(value)));
    }

    /** Decomposes a valid JSON number literal into sign, digits and scale. */
    public static Decomposed decompose(String literal) {
        int sign = 1;
        String body = literal;
        if (body.startsWith("-")) {
            sign = -1;
            body = body.substring(1);
        }

        String exponentText = "";
        int eIndex = body.indexOf('e');
        if (eIndex < 0) {
            eIndex = body.indexOf('E');
        }
        if (eIndex >= 0) {
            exponentText = body.substring(eIndex + 1);
            body = body.substring(0, eIndex);
        }

        SignedDecimal exponent;
        if (exponentText.isEmpty()) {
            exponent = new SignedDecimal(0, "");
        } else if (exponentText.startsWith("-")) {
            exponent = normalize(-1, exponentText.substring(1));
        } else if (exponentText.startsWith("+")) {
            exponent = normalize(1, exponentText.substring(1));
        } else {
            exponent = normalize(1, exponentText);
        }

        int dot = body.indexOf('.');
        String integerPart;
        String fractionPart;
        if (dot >= 0) {
            integerPart = body.substring(0, dot);
            fractionPart = body.substring(dot + 1);
        } else {
            integerPart = body;
            fractionPart = "";
        }

        String digits = stripLeadingZeros(integerPart + fractionPart);
        if (digits.isEmpty()) {
            return new Decomposed(0, "", new SignedDecimal(0, ""));
        }

        int end = digits.length();
        while (end > 0 && digits.charAt(end - 1) == '0') {
            end--;
        }
        int trailing = digits.length() - end;
        digits = digits.substring(0, end);

        long offset = (long) digits.length() + trailing - fractionPart.length();
        SignedDecimal scale = signedAdd(exponent, signedFromInt(offset));
        return new Decomposed(sign, digits, scale);
    }

    static int compareSigned(SignedDecimal a, SignedDecimal b) {
        if (a.sign() != b.sign()) {
            return a.sign() < b.sign() ? -1 : 1;
        }
        if (a.sign() == 0) {
            return 0;
        }
        int order = compareUnsigned(a.digits(), b.digits());
        return a.sign() > 0 ? order : -order;
    }

    static int compareMagnitude(String digitsA, SignedDecimal scaleA,
                                String digitsB, SignedDecimal scaleB) {
        int order = compareSigned(scaleA, scaleB);
        if (order != 0) {
            return order;
        }
        int width = Math.max(digitsA.length(), digitsB.length());
        for (int i = 0; i < width; i++) {
            char a = i < digitsA.length() ? digitsA.charAt(i) : '0';
            char b = i < digitsB.length() ? digitsB.charAt(i) : '0';
            if (a != b) {
                return a < b ? -1 : 1;
            }
        }
        return 0;
    }

    /**
     * Compares two JSON number literals by exact mathematical value.
     *
     * @return -1 when {@code a < b}, 0 when equal, 1 when {@code a > b}
     */
    public static int compareNumbers(String a, String b) {
        Decomposed left = decompose(a);
        Decomposed right = decompose(b);

        if (left.sign() != right.sign()) {
            return left.sign() < right.sign() ? -1 : 1;
        }
        if (left.sign() == 0) {
            return 0;
        }

        int magnitude = compareMagnitude(left.digits(), left.scale(), right.digits(), right.scale());
        return left.sign() > 0 ? magnitude : -magnitude;
    }
}
