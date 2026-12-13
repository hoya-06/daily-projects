import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.PrintStream;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 1 — tests for {@link UnitConverter} and {@link Main}.
 *
 * <p>Kept dependency-free on purpose: a tiny assertion harness replaces JUnit,
 * so the project builds with nothing but a JDK. Run with {@code java -cp out
 * UnitConverterTest}; the process exits with status 1 if anything fails.
 */
public final class UnitConverterTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();

    private UnitConverterTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    public static void main(String[] args) {
        // --- unit names ---------------------------------------------------
        check("symbol passes through", () -> assertEquals("km", UnitConverter.normalizeUnit("km")));
        check("case and spaces are ignored", () -> assertEquals("km", UnitConverter.normalizeUnit("  KM ")));
        check("alias expands", () -> assertEquals("km", UnitConverter.normalizeUnit("Kilometers")));
        check("alias expands (pound)", () -> assertEquals("lb", UnitConverter.normalizeUnit("pound")));
        check("alias expands (celsius)", () -> assertEquals("c", UnitConverter.normalizeUnit("celsius")));
        check("plural alias expands", () -> assertEquals("lb", UnitConverter.normalizeUnit("pounds")));
        check("empty unit is rejected", () -> assertThrows(() -> UnitConverter.normalizeUnit("   "), "empty"));
        check("unknown unit is rejected", () -> assertThrows(() -> UnitConverter.unitOf("parsec"), "Unknown unit"));
        check("category lookup", () -> assertEquals(UnitConverter.Category.MASS, UnitConverter.categoryOf("kg")));
        check("units in category are sorted", () -> assertEquals("c, f, k",
                String.join(", ", UnitConverter.unitsIn(UnitConverter.Category.TEMPERATURE))));

        // --- values -------------------------------------------------------
        check("integer value", () -> assertEquals(10.0, UnitConverter.parseValue("10")));
        check("decimal value with spaces", () -> assertEquals(-3.5, UnitConverter.parseValue(" -3.5 ")));
        check("scientific notation", () -> assertEquals(1000.0, UnitConverter.parseValue("1e3")));
        check("text value is rejected", () -> assertThrows(() -> UnitConverter.parseValue("ten"), "not a number"));
        check("empty value is rejected", () -> assertThrows(() -> UnitConverter.parseValue(""), "empty"));
        check("NaN is rejected", () -> assertThrows(() -> UnitConverter.parseValue("NaN"), "not a number"));
        check("infinity is rejected", () -> assertThrows(() -> UnitConverter.parseValue("Infinity"), "not a number"));
        check("type suffix is rejected", () -> assertThrows(() -> UnitConverter.parseValue("10d"), "not a number"));
        check("overflow is rejected", () -> assertThrows(() -> UnitConverter.parseValue("1e999"), "finite"));
        check("digit separators are rejected", () -> assertThrows(() -> UnitConverter.parseValue("1_000"), "not a number"));

        // --- conversions --------------------------------------------------
        check("1 km = 1000 m", () -> assertNear(1000.0, UnitConverter.convert(1, "km", "m"), 1e-9));
        check("250 cm = 2.5 m", () -> assertNear(2.5, UnitConverter.convert(250, "cm", "m"), 1e-12));
        check("1 mi = 5280 ft", () -> assertNear(5280.0, UnitConverter.convert(1, "mi", "ft"), 1e-9));
        check("12 in = 1 ft", () -> assertNear(1.0, UnitConverter.convert(12, "in", "ft"), 1e-12));
        check("1 kg = 2.2046226218 lb", () -> assertNear(2.2046226218, UnitConverter.convert(1, "kg", "lb"), 1e-9));
        check("1000 g = 1 kg", () -> assertNear(1.0, UnitConverter.convert(1000, "g", "kg"), 1e-12));
        check("100 c = 212 f", () -> assertNear(212.0, UnitConverter.convert(100, "c", "f"), 1e-9));
        check("-40 c = -40 f", () -> assertNear(-40.0, UnitConverter.convert(-40, "c", "f"), 1e-9));
        check("32 f = 0 c", () -> assertNear(0.0, UnitConverter.convert(32, "f", "c"), 1e-9));
        check("0 c = 273.15 k", () -> assertNear(273.15, UnitConverter.convert(0, "c", "k"), 1e-9));
        check("300 k = 26.85 c", () -> assertNear(26.85, UnitConverter.convert(300, "k", "c"), 1e-9));
        check("1 l = 1000 ml", () -> assertNear(1000.0, UnitConverter.convert(1, "l", "ml"), 1e-9));
        check("2 cup = 473.176473 ml", () -> assertNear(473.176473, UnitConverter.convert(2, "cup", "ml"), 1e-6));
        check("aliases work in convert", () -> assertNear(1000.0, UnitConverter.convert(1, "kilometer", "meter"), 1e-9));

        for (UnitConverter.Category category : UnitConverter.Category.values()) {
            for (String source : UnitConverter.unitsIn(category)) {
                for (String target : UnitConverter.unitsIn(category)) {
                    check("round trip " + source + " -> " + target, () -> assertEquals(42.5,
                            UnitConverter.convert(UnitConverter.convert(42.5, source, target), target, source),
                            1e-9));
                }
            }
        }

        check("mixed categories are rejected", () -> assertThrows(
                () -> UnitConverter.convert(1, "km", "kg"), "Cannot convert km (length) to kg (mass)"));
        check("below absolute zero is rejected", () -> assertThrows(
                () -> UnitConverter.convert(-300, "c", "k"), "absolute zero"));

        // --- formatting ---------------------------------------------------
        check("six significant digits", () -> assertEquals("6.21371", UnitConverter.formatValue(6.213711922, 6)));
        check("whole number loses its decimals", () -> assertEquals("212", UnitConverter.formatValue(212.0, 6)));
        check("no negative zero", () -> assertEquals("0", UnitConverter.formatValue(-0.0, 3)));
        check("precision 3", () -> assertEquals("6.21", UnitConverter.formatValue(6.213711922, 3)));
        check("precision must be positive", () -> assertThrows(() -> UnitConverter.formatValue(1.0, 0), "Precision"));
        check("full line", () -> assertEquals("100 c = 212 f", UnitConverter.convertText("100", "c", "f", 6)));

        // --- command line -------------------------------------------------
        check("cli converts", () -> {
            CliResult result = cli("10", "km", "mi");
            assertEquals(0, result.code());
            assertEquals("10 km = 6.21371 mi", result.out().trim());
        });
        check("cli accepts a negative value", () -> {
            CliResult result = cli("-40", "c", "f");
            assertEquals(0, result.code());
            assertEquals("-40 c = -40 f", result.out().trim());
        });
        check("cli precision option", () -> {
            CliResult result = cli("10", "km", "mi", "-p", "3");
            assertEquals("10 km = 6.21 mi", result.out().trim());
        });
        check("cli lists everything", () -> {
            CliResult result = cli("--list");
            assertEquals(0, result.code());
            for (String category : List.of("length", "mass", "temperature", "volume")) {
                assertTrue(result.out().contains(category + ":"), "missing " + category);
            }
        });
        check("cli lists one category", () -> {
            CliResult result = cli("--list", "temperature");
            assertEquals(0, result.code());
            assertEquals("temperature: c, f, k", result.out().trim());
        });
        check("cli rejects an unknown category", () -> {
            CliResult result = cli("--list", "speed");
            assertEquals(2, result.code());
            assertTrue(result.err().contains("Unknown category"), "unexpected stderr: " + result.err());
        });
        check("cli reports a conversion error", () -> {
            CliResult result = cli("5", "kg", "km");
            assertEquals(2, result.code());
            assertTrue(result.err().contains("Cannot convert"), "unexpected stderr: " + result.err());
        });
        check("cli rejects a missing unit", () -> {
            CliResult result = cli("5", "kg");
            assertEquals(2, result.code());
        });
        check("cli rejects an unknown option", () -> {
            CliResult result = cli("--colour");
            assertEquals(2, result.code());
        });
        check("cli help explains usage", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.code());
            assertTrue(result.out().contains("Usage:"), "missing usage text");
        });
        check("interactive mode converts until quit", () -> {
            CliResult result = interactive("10 km mi\nquit\n");
            assertEquals(0, result.code());
            assertTrue(result.out().contains("10 km = 6.21371 mi"), "unexpected output: " + result.out());
        });

        report();
    }

    /* ------------------------------------------------------------------ */
    /* Harness                                                            */
    /* ------------------------------------------------------------------ */

    private static void check(String name, Check body) {
        try {
            body.run();
            passed++;
        } catch (Throwable failure) {
            failures.add(name + " — " + failure.getMessage());
        }
    }

    private static void assertEquals(Object expected, Object actual) {
        if (!expected.equals(actual)) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertEquals(double expected, double actual, double epsilon) {
        if (Math.abs(expected - actual) > epsilon) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertNear(double expected, double actual, double epsilon) {
        assertEquals(expected, actual, epsilon);
    }

    private static void assertTrue(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void assertThrows(Check body, String expectedMessagePart) {
        try {
            body.run();
        } catch (AssertionError failure) {
            throw failure;
        } catch (Exception e) {
            String message = e.getMessage() == null ? "" : e.getMessage();
            if (!message.contains(expectedMessagePart)) {
                throw new AssertionError("message <" + message + "> does not contain <"
                        + expectedMessagePart + ">");
            }
            return;
        }
        throw new AssertionError("expected an exception containing <" + expectedMessagePart + ">");
    }

    private static void report() {
        int total = passed + failures.size();
        for (String failure : failures) {
            System.err.println("FAIL: " + failure);
        }
        if (failures.isEmpty()) {
            System.out.println("OK — " + passed + "/" + total + " tests passed");
            System.exit(0);
        }
        System.out.println("FAILED — " + failures.size() + "/" + total + " tests failed");
        System.exit(1);
    }

    /* ------------------------------------------------------------------ */
    /* CLI helpers                                                        */
    /* ------------------------------------------------------------------ */

    private record CliResult(int code, String out, String err) {
    }

    private static CliResult cli(String... args) {
        return execute(args, "");
    }

    private static CliResult interactive(String stdin) {
        return execute(new String[0], stdin);
    }

    private static CliResult execute(String[] args, String stdin) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        BufferedReader in = new BufferedReader(new StringReader(stdin));
        int code = Main.run(args, out, err, in);
        out.flush();
        err.flush();
        return new CliResult(code, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }
}
