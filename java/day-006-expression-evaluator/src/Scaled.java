import java.math.BigInteger;

/**
 * Day 6 — exact fixed-point numbers held as scaled 64-bit integers.
 *
 * <p>Every value is the real number multiplied by {@link #SCALE} (one million)
 * and held in a {@code long}. Six fraction digits are enough for the
 * arithmetic this program is meant for, and — unlike binary floating point —
 * the result of {@code 0.1 + 0.2} is exactly {@code 0.3} in Java, Python and
 * C alike.
 *
 * <p>The magnitude of every stored value is limited to {@link #MAX_UNITS}
 * (1e18 units, that is 10^12). Every operation is checked against that limit,
 * so an overflowing sum is reported as an error rather than wrapping around
 * into a silent wrong answer. Intermediates are computed with
 * {@link BigInteger}, which keeps the checks simple and correct.
 *
 * <p>Rounding (for multiplication, division and negative powers) is half away
 * from zero: {@code 2 / 3} is {@code 0.666667} and {@code -2 / 3} is
 * {@code -0.666667}.
 */
public final class Scaled {

    /** Fraction digits kept: one unit is 1e-6. */
    public static final long SCALE = 1_000_000L;

    /** Fraction digits a written decimal may have. */
    public static final int FRACTION_DIGITS = 6;

    /** Largest magnitude of a number in whole units. */
    public static final long MAX_MAGNITUDE = 1_000_000_000_000L;

    /** Largest magnitude of a stored value, in units of 1e-6. */
    public static final long MAX_UNITS = MAX_MAGNITUDE * SCALE;

    /** Largest absolute exponent accepted by {@code ^}. */
    public static final long MAX_EXPONENT = 1000L;

    private static final BigInteger SCALE_BIG = BigInteger.valueOf(SCALE);
    private static final BigInteger MAX_BIG = BigInteger.valueOf(MAX_UNITS);

    private Scaled() {
        // utility class
    }

    /** An arithmetic operation that cannot be carried out. */
    public static final class Fault extends RuntimeException {
        private static final long serialVersionUID = 1L;

        public Fault(String message) {
            super(message);
        }
    }

    /** Returns {@code value}, or throws when it leaves the supported range. */
    public static long checkRange(BigInteger value) {
        if (value.compareTo(MAX_BIG) > 0 || value.compareTo(MAX_BIG.negate()) < 0) {
            throw new Fault("arithmetic overflow.");
        }
        return value.longValue();
    }

    /** {@code numerator / denominator} rounded to an integer, halves away from zero. */
    public static BigInteger roundHalfAway(BigInteger numerator, BigInteger denominator) {
        if (denominator.signum() <= 0) {
            throw new IllegalArgumentException("denominator must be positive");
        }
        boolean negative = numerator.signum() < 0;
        BigInteger[] parts = numerator.abs().divideAndRemainder(denominator);
        BigInteger quotient = parts[0];
        if (parts[1].shiftLeft(1).compareTo(denominator) >= 0) {
            quotient = quotient.add(BigInteger.ONE);
        }
        return negative ? quotient.negate() : quotient;
    }

    /** Integer division that truncates toward zero, as C and Java do. */
    public static BigInteger truncatingQuotient(BigInteger numerator, BigInteger denominator) {
        BigInteger quotient = numerator.abs().divide(denominator.abs());
        if (numerator.signum() * denominator.signum() < 0) {
            quotient = quotient.negate();
        }
        return quotient;
    }

    public static long add(long left, long right) {
        return checkRange(BigInteger.valueOf(left).add(BigInteger.valueOf(right)));
    }

    public static long subtract(long left, long right) {
        return checkRange(BigInteger.valueOf(left).subtract(BigInteger.valueOf(right)));
    }

    public static long negate(long value) {
        return checkRange(BigInteger.valueOf(value).negate());
    }

    public static long multiply(long left, long right) {
        BigInteger product = BigInteger.valueOf(left).multiply(BigInteger.valueOf(right));
        return checkRange(roundHalfAway(product, SCALE_BIG));
    }

    public static long divide(long left, long right) {
        if (right == 0) {
            throw new Fault("division by zero.");
        }
        BigInteger numerator = BigInteger.valueOf(left).multiply(SCALE_BIG);
        BigInteger denominator = BigInteger.valueOf(right);
        if (denominator.signum() < 0) {
            numerator = numerator.negate();
            denominator = denominator.negate();
        }
        return checkRange(roundHalfAway(numerator, denominator));
    }

    public static long modulo(long left, long right) {
        if (right == 0) {
            throw new Fault("division by zero.");
        }
        BigInteger a = BigInteger.valueOf(left);
        BigInteger b = BigInteger.valueOf(right);
        return left - truncatingQuotient(a, b).multiply(b).longValue();
    }

    private static long powerPositive(long base, long exponent) {
        long result = SCALE; // 1.0
        long factor = base;
        long remaining = exponent;
        while (remaining > 0) {
            if ((remaining & 1L) == 1L) {
                result = multiply(result, factor);
            }
            remaining >>= 1;
            if (remaining > 0) {
                factor = multiply(factor, factor);
            }
        }
        return result;
    }

    public static long power(long base, long exponentUnits) {
        if (exponentUnits % SCALE != 0) {
            throw new Fault("exponent must be an integer.");
        }
        long exponent = exponentUnits / SCALE;
        if (exponent > MAX_EXPONENT || exponent < -MAX_EXPONENT) {
            throw new Fault("exponent is too large (limit 1000).");
        }
        if (exponent < 0 && base == 0) {
            throw new Fault("zero cannot be raised to a negative exponent.");
        }
        if (exponent >= 0) {
            return powerPositive(base, exponent);
        }
        long positive = powerPositive(base, -exponent);
        return divide(SCALE, positive);
    }

    /** Renders a scaled value with no trailing fraction zeros. */
    public static String format(long units) {
        String sign = units < 0 ? "-" : "";
        long magnitude = Math.abs(units);
        long whole = magnitude / SCALE;
        long fraction = magnitude % SCALE;
        if (fraction == 0) {
            return sign + whole;
        }
        String digits = String.format("%06d", fraction);
        int end = digits.length();
        while (end > 0 && digits.charAt(end - 1) == '0') {
            end--;
        }
        return sign + whole + "." + digits.substring(0, end);
    }
}
