import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.PrintStream;
import java.math.BigInteger;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.TreeMap;

/**
 * Day 6 — tests for the scaled arithmetic, tokenizer, parser, evaluator,
 * reports and CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out ExprCalcTest}; the process exits with status 1 if
 * anything fails.
 */
public final class ExprCalcTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();

    private ExprCalcTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    /** The outcome of running the CLI in-process. */
    private record CliResult(int status, String out, String err) {
    }

    public static void main(String[] args) throws Exception {
        formatChecks();
        roundingChecks();
        arithmeticChecks();
        overflowChecks();
        powerChecks();
        tokenChecks();
        tokenErrorChecks();
        structureChecks();
        precedenceChecks();
        syntaxErrorChecks();
        evaluationChecks();
        evaluationErrorChecks();
        reportChecks();
        cliChecks();
        reportResults();
    }

    // -- harness ------------------------------------------------------------

    private static void check(String name, Check body) {
        try {
            body.run();
            passed++;
        } catch (Throwable failure) {
            String message = failure.getMessage();
            failures.add(name + " — " + (message == null ? failure.toString() : message));
        }
    }

    private static void assertEquals(Object expected, Object actual) {
        if (!Objects.equals(expected, actual)) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertTrue(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void reportResults() {
        if (failures.isEmpty()) {
            System.out.println(passed + " checks passed.");
        } else {
            for (String failure : failures) {
                System.err.println("FAIL: " + failure);
            }
            System.out.println(passed + " passed, " + failures.size() + " failed.");
            System.exit(1);
        }
    }

    // -- helpers ------------------------------------------------------------

    private static List<Parser.Statement> parse(String text) throws Exception {
        return Parser.parseProgram(Tokenizer.tokenize(text));
    }

    private static Evaluator evaluateInto(String text, List<Long> out) throws Exception {
        Evaluator evaluator = new Evaluator();
        out.addAll(evaluator.run(parse(text)));
        return evaluator;
    }

    private static List<Long> evaluate(String text) throws Exception {
        List<Long> out = new ArrayList<>();
        evaluateInto(text, out);
        return out;
    }

    private static List<String> strings(String text) throws Exception {
        List<String> out = new ArrayList<>();
        for (Long value : evaluate(text)) {
            out.add(Scaled.format(value));
        }
        return out;
    }

    private static void expectExpressionError(String text, int line, int column, String message)
            throws Exception {
        try {
            evaluate(text);
        } catch (ExpressionException e) {
            assertEquals(line, e.line());
            assertEquals(column, e.column());
            assertEquals(message, e.getMessage());
            return;
        }
        throw new AssertionError("expected the error <" + message + "> for <" + text + ">");
    }

    private static CliResult runCli(String[] args) {
        return runCli(args, new byte[0]);
    }

    private static CliResult runCli(String[] args, String stdinText) {
        return runCli(args, stdinText.getBytes(StandardCharsets.UTF_8));
    }

    private static CliResult runCli(String[] args, byte[] stdinBytes) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err, new ByteArrayInputStream(stdinBytes));
        out.flush();
        err.flush();
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    // -- scaled numbers -----------------------------------------------------

    private static void formatChecks() {
        check("zero formats as 0", () -> assertEquals("0", Scaled.format(0)));
        check("integer units format plainly",
                () -> assertEquals("3", Scaled.format(3 * Scaled.SCALE)));
        check("negative integer", () -> assertEquals("-3", Scaled.format(-3 * Scaled.SCALE)));
        check("one fraction digit", () -> assertEquals("3.5", Scaled.format(3_500_000)));
        check("negative decimal", () -> assertEquals("-0.25", Scaled.format(-250_000)));
        check("smallest unit", () -> assertEquals("0.000001", Scaled.format(1)));
        check("negative smallest unit", () -> assertEquals("-0.000001", Scaled.format(-1)));
        check("maximum value", () -> assertEquals("1000000000000",
                Scaled.format(Scaled.MAX_UNITS)));
        check("negative maximum", () -> assertEquals("-1000000000000",
                Scaled.format(-Scaled.MAX_UNITS)));
    }

    private static void roundingChecks() {
        check("half rounds away from zero", () -> {
            assertEquals(BigInteger.ONE, Scaled.roundHalfAway(BigInteger.ONE, BigInteger.TWO));
            assertEquals(BigInteger.ONE.negate(),
                    Scaled.roundHalfAway(BigInteger.ONE.negate(), BigInteger.TWO));
        });
        check("three halves round to two",
                () -> assertEquals(BigInteger.TWO,
                        Scaled.roundHalfAway(BigInteger.valueOf(3), BigInteger.TWO)));
        check("five thirds round to two",
                () -> assertEquals(BigInteger.TWO,
                        Scaled.roundHalfAway(BigInteger.valueOf(5), BigInteger.valueOf(3))));
        check("negative five thirds round to minus two",
                () -> assertEquals(BigInteger.TWO.negate(),
                        Scaled.roundHalfAway(BigInteger.valueOf(-5), BigInteger.valueOf(3))));
        check("truncating quotient positive",
                () -> assertEquals(BigInteger.valueOf(3),
                        Scaled.truncatingQuotient(BigInteger.valueOf(7), BigInteger.TWO)));
        check("truncating quotient negative",
                () -> assertEquals(BigInteger.valueOf(-3),
                        Scaled.truncatingQuotient(BigInteger.valueOf(-7), BigInteger.TWO)));
        check("truncating quotient mixed signs",
                () -> assertEquals(BigInteger.valueOf(-3),
                        Scaled.truncatingQuotient(BigInteger.valueOf(7), BigInteger.TWO.negate())));
    }

    private static void arithmeticChecks() {
        check("add", () -> assertEquals(3_750_000L,
                Scaled.add(1_500_000L, 2_250_000L)));
        check("subtract", () -> assertEquals(-1_500_000L,
                Scaled.subtract(2 * Scaled.SCALE, 3_500_000L)));
        check("0.1 + 0.2 is exactly 0.3",
                () -> assertEquals("0.3", Scaled.format(Scaled.add(100_000L, 200_000L))));
        check("multiply integers",
                () -> assertEquals("6", Scaled.format(Scaled.multiply(2 * Scaled.SCALE, 3 * Scaled.SCALE))));
        check("multiply decimals",
                () -> assertEquals("0.02", Scaled.format(Scaled.multiply(100_000L, 200_000L))));
        check("multiply rounding tie",
                () -> assertEquals(1L, Scaled.multiply(1L, 500_000L)));
        check("negative multiply rounding tie",
                () -> assertEquals(-1L, Scaled.multiply(-1L, 500_000L)));
        check("multiply tiny values to zero",
                () -> assertEquals(0L, Scaled.multiply(3L, 2L)));
        check("divide into half",
                () -> assertEquals("0.5", Scaled.format(Scaled.divide(Scaled.SCALE, 2 * Scaled.SCALE))));
        check("divide two thirds",
                () -> assertEquals("0.666667", Scaled.format(Scaled.divide(2 * Scaled.SCALE, 3 * Scaled.SCALE))));
        check("divide negative two thirds",
                () -> assertEquals("-0.666667", Scaled.format(Scaled.divide(-2 * Scaled.SCALE, 3 * Scaled.SCALE))));
        check("divide with negative divisor",
                () -> assertEquals("-0.333333", Scaled.format(Scaled.divide(Scaled.SCALE, -3 * Scaled.SCALE))));
        check("divide two negatives",
                () -> assertEquals("0.25", Scaled.format(Scaled.divide(-Scaled.SCALE, -4 * Scaled.SCALE))));
        check("modulo truncates toward zero", () -> {
            assertEquals("1.5", Scaled.format(Scaled.modulo(7_500_000L, 2 * Scaled.SCALE)));
            assertEquals("-1.5", Scaled.format(Scaled.modulo(-7_500_000L, 2 * Scaled.SCALE)));
            assertEquals("1.5", Scaled.format(Scaled.modulo(7_500_000L, -2 * Scaled.SCALE)));
            assertEquals("-1.5", Scaled.format(Scaled.modulo(-7_500_000L, -2 * Scaled.SCALE)));
        });
        check("negate", () -> assertEquals(-5 * Scaled.SCALE, Scaled.negate(5 * Scaled.SCALE)));
        check("divide by zero is a fault", () -> {
            try {
                Scaled.divide(1, 0);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("division by zero.", fault.getMessage());
            }
        });
        check("modulo by zero is a fault", () -> {
            try {
                Scaled.modulo(1, 0);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("division by zero.", fault.getMessage());
            }
        });
    }

    private static void overflowChecks() {
        check("add overflow", () -> {
            try {
                Scaled.add(Scaled.MAX_UNITS, 1);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("arithmetic overflow.", fault.getMessage());
            }
        });
        check("subtract overflow", () -> {
            try {
                Scaled.subtract(-Scaled.MAX_UNITS, 1);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("arithmetic overflow.", fault.getMessage());
            }
        });
        check("multiply overflow", () -> {
            try {
                Scaled.multiply(Scaled.MAX_UNITS, 2 * Scaled.SCALE);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("arithmetic overflow.", fault.getMessage());
            }
        });
        check("divide overflow", () -> {
            try {
                Scaled.divide(Scaled.MAX_UNITS, Scaled.SCALE / 1000);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("arithmetic overflow.", fault.getMessage());
            }
        });
        check("exact limit is allowed",
                () -> assertEquals(Scaled.MAX_UNITS, Scaled.add(Scaled.MAX_UNITS - 1, 1)));
    }

    private static void powerChecks() {
        check("small power", () -> assertEquals(1024 * Scaled.SCALE,
                Scaled.power(2 * Scaled.SCALE, 10 * Scaled.SCALE)));
        check("power zero", () -> assertEquals(Scaled.SCALE, Scaled.power(2 * Scaled.SCALE, 0)));
        check("zero to zero is one", () -> assertEquals(Scaled.SCALE, Scaled.power(0, 0)));
        check("zero to positive is zero", () -> assertEquals(0L, Scaled.power(0, 5 * Scaled.SCALE)));
        check("negative power", () -> assertEquals("0.5",
                Scaled.format(Scaled.power(2 * Scaled.SCALE, -1 * Scaled.SCALE))));
        check("negative power of four", () -> assertEquals("0.25",
                Scaled.format(Scaled.power(4 * Scaled.SCALE, -1 * Scaled.SCALE))));
        check("small negative power", () -> assertEquals("0.000977",
                Scaled.format(Scaled.power(2 * Scaled.SCALE, -10 * Scaled.SCALE))));
        check("fractional exponent rejected", () -> {
            try {
                Scaled.power(4 * Scaled.SCALE, 500_000);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("exponent must be an integer.", fault.getMessage());
            }
        });
        check("huge exponent rejected", () -> {
            try {
                Scaled.power(2 * Scaled.SCALE, 1001 * Scaled.SCALE);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("exponent is too large (limit 1000).", fault.getMessage());
            }
        });
        check("negative huge exponent rejected", () -> {
            try {
                Scaled.power(2 * Scaled.SCALE, -1001 * Scaled.SCALE);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("exponent is too large (limit 1000).", fault.getMessage());
            }
        });
        check("zero negative exponent rejected", () -> {
            try {
                Scaled.power(0, -1 * Scaled.SCALE);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("zero cannot be raised to a negative exponent.",
                        fault.getMessage());
            }
        });
        check("overflow during power", () -> {
            try {
                Scaled.power(2 * Scaled.SCALE, 100 * Scaled.SCALE);
                throw new AssertionError("expected a fault");
            } catch (Scaled.Fault fault) {
                assertEquals("arithmetic overflow.", fault.getMessage());
            }
        });
    }

    // -- tokenizer ----------------------------------------------------------

    private static void tokenChecks() throws Exception {
        check("empty input is only EOF", () -> {
            List<Tokenizer.Token> tokens = Tokenizer.tokenize("");
            assertEquals(1, tokens.size());
            assertEquals(Tokenizer.Kind.EOF, tokens.get(0).kind());
            assertEquals(1, tokens.get(0).line());
            assertEquals(1, tokens.get(0).column());
        });
        check("whitespace only", () ->
                assertEquals(1, Tokenizer.tokenize("   \t  ").size()));
        check("operators", () -> {
            List<Tokenizer.Kind> kinds = new ArrayList<>();
            for (Tokenizer.Token token : Tokenizer.tokenize("+ - * / % ^ ( ) = ;")) {
                kinds.add(token.kind());
            }
            assertEquals(Arrays.asList(
                    Tokenizer.Kind.PLUS, Tokenizer.Kind.MINUS, Tokenizer.Kind.STAR,
                    Tokenizer.Kind.SLASH, Tokenizer.Kind.PERCENT, Tokenizer.Kind.CARET,
                    Tokenizer.Kind.LPAREN, Tokenizer.Kind.RPAREN, Tokenizer.Kind.EQUALS,
                    Tokenizer.Kind.SEP, Tokenizer.Kind.EOF), kinds);
        });
        check("integers and decimals", () -> {
            List<Tokenizer.Token> tokens = Tokenizer.tokenize("12 0 3.5 0.125 007");
            assertEquals(12_000_000L, tokens.get(0).units());
            assertEquals("12", tokens.get(0).text());
            assertEquals(0L, tokens.get(1).units());
            assertEquals(3_500_000L, tokens.get(2).units());
            assertEquals(125_000L, tokens.get(3).units());
            assertEquals(7_000_000L, tokens.get(4).units());
        });
        check("maximum literal", () -> assertEquals(1_000_000_000_000_000_000L,
                        Tokenizer.tokenize("1000000000000").get(0).units()));
        check("identifiers", () -> {
            List<Tokenizer.Token> tokens = Tokenizer.tokenize("x _y value_2");
            assertEquals("x", tokens.get(0).text());
            assertEquals("_y", tokens.get(1).text());
            assertEquals("value_2", tokens.get(2).text());
        });
        check("newline styles", () -> {
            List<Tokenizer.Token> seps = new ArrayList<>();
            for (Tokenizer.Token token : Tokenizer.tokenize("1\n2\r\n3\r4")) {
                if (token.kind() == Tokenizer.Kind.SEP) {
                    seps.add(token);
                }
            }
            assertEquals(3, seps.size());
            assertEquals("1:2 2:2 3:2", seps.get(0).line() + ":" + seps.get(0).column()
                    + " " + seps.get(1).line() + ":" + seps.get(1).column()
                    + " " + seps.get(2).line() + ":" + seps.get(2).column());
        });
        check("comment runs to end of line", () -> {
            List<Tokenizer.Kind> kinds = new ArrayList<>();
            for (Tokenizer.Token token : Tokenizer.tokenize("1 + 2 # a note\n3")) {
                kinds.add(token.kind());
            }
            assertEquals(Arrays.asList(Tokenizer.Kind.NUMBER, Tokenizer.Kind.PLUS,
                    Tokenizer.Kind.NUMBER, Tokenizer.Kind.SEP, Tokenizer.Kind.NUMBER,
                    Tokenizer.Kind.EOF), kinds);
        });
        check("comment at end of input", () ->
                assertEquals(2, Tokenizer.tokenize("5 # note").size()));
        check("describe", () -> {
            List<Tokenizer.Token> tokens = Tokenizer.tokenize("12 x + ;");
            assertEquals("number '12'", Tokenizer.describe(tokens.get(0)));
            assertEquals("identifier 'x'", Tokenizer.describe(tokens.get(1)));
            assertEquals("'+'", Tokenizer.describe(tokens.get(2)));
            assertEquals("end of statement", Tokenizer.describe(tokens.get(3)));
            assertEquals("end of input", Tokenizer.describe(tokens.get(4)));
        });
        check("eof position after newline", () -> {
            List<Tokenizer.Token> tokens = Tokenizer.tokenize("1 +\r\n");
            Tokenizer.Token eof = tokens.get(tokens.size() - 1);
            assertEquals(2, eof.line());
            assertEquals(1, eof.column());
        });
        check("column counts code points", () -> {
            try {
                Tokenizer.tokenize("1 + 가");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(1, e.line());
                assertEquals(5, e.column());
                assertEquals("unexpected character '가'.", e.getMessage());
            }
        });
    }

    private static void tokenErrorChecks() throws Exception {
        check("unexpected character", () -> {
            try {
                Tokenizer.tokenize("1 $ 2");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(1, e.line());
                assertEquals(3, e.column());
                assertEquals("unexpected character '$'.", e.getMessage());
            }
        });
        check("unexpected control character", () -> {
            try {
                Tokenizer.tokenize("1 \u0001 2");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(3, e.column());
                assertEquals("unexpected control character U+0001.", e.getMessage());
            }
        });
        check("delete character is a control character", () -> {
            try {
                Tokenizer.tokenize("1 \u007f");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals("unexpected control character U+007F.", e.getMessage());
            }
        });
        check("a bare dot", () -> {
            try {
                Tokenizer.tokenize(".5");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals("unexpected character '.'.", e.getMessage());
            }
        });
        check("missing digit after point", () -> {
            try {
                Tokenizer.tokenize("1.");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(1, e.line());
                assertEquals(2, e.column());
                assertEquals("expected a digit after the decimal point.", e.getMessage());
            }
        });
        check("double point", () -> {
            try {
                Tokenizer.tokenize("1..2");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(2, e.column());
                assertEquals("expected a digit after the decimal point.", e.getMessage());
            }
        });
        check("too many fraction digits", () -> {
            try {
                Tokenizer.tokenize("0.1234567");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(1, e.line());
                assertEquals(9, e.column());
                assertEquals("too many fraction digits (limit 6).", e.getMessage());
            }
        });
        check("number too large", () -> {
            try {
                Tokenizer.tokenize("1000000000001");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(1, e.line());
                assertEquals(1, e.column());
                assertEquals("number is too large.", e.getMessage());
            }
        });
        check("long number too large", () -> {
            try {
                Tokenizer.tokenize("999999999999999999999999");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals("number is too large.", e.getMessage());
            }
        });
        check("fraction pushes value past the limit", () -> {
            try {
                Tokenizer.tokenize("1000000000000.000001");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals("number is too large.", e.getMessage());
            }
        });
        check("leading zeros do not overflow",
                () -> assertEquals(12_000_000L,
                        Tokenizer.tokenize("000000000000000012").get(0).units()));
        check("error on the second line", () -> {
            try {
                Tokenizer.tokenize("1 +\n2 $");
                throw new AssertionError("expected an error");
            } catch (ExpressionException e) {
                assertEquals(2, e.line());
                assertEquals(3, e.column());
                assertEquals("unexpected character '$'.", e.getMessage());
            }
        });
    }

    // -- parser -------------------------------------------------------------

    private static void structureChecks() throws Exception {
        check("empty program", () -> {
            assertEquals(0, parse("").size());
            assertEquals(0, parse("  \n ; \r\n ; ").size());
        });
        check("number statement", () -> {
            List<Parser.Statement> statements = parse("42");
            assertEquals(1, statements.size());
            assertTrue(statements.get(0) instanceof Parser.ExpressionStatement,
                    "expression statement");
            assertEquals(new Parser.NumberNode(42 * Scaled.SCALE),
                    ((Parser.ExpressionStatement) statements.get(0)).expression());
        });
        check("assignment", () -> {
            List<Parser.Statement> statements = parse("total = 1 + 2");
            assertTrue(statements.get(0) instanceof Parser.Assignment, "assignment");
            Parser.Assignment assignment = (Parser.Assignment) statements.get(0);
            assertEquals("total", assignment.name());
            assertEquals(1, assignment.line());
            assertEquals(1, assignment.column());
        });
        check("precedence shape", () -> {
            Parser.Expression tree =
                    ((Parser.ExpressionStatement) parse("1 + 2 * 3").get(0)).expression();
            Parser.BinaryNode binary = (Parser.BinaryNode) tree;
            assertEquals('+', binary.op());
            assertEquals('*', ((Parser.BinaryNode) binary.right()).op());
        });
        check("parentheses change shape", () -> {
            Parser.BinaryNode binary =
                    (Parser.BinaryNode) ((Parser.ExpressionStatement) parse("(1 + 2) * 3").get(0))
                            .expression();
            assertEquals('*', binary.op());
            assertEquals('+', ((Parser.BinaryNode) binary.left()).op());
        });
        check("unary binds looser than power", () -> {
            Parser.UnaryNode unary =
                    (Parser.UnaryNode) ((Parser.ExpressionStatement) parse("-2 ^ 2").get(0))
                            .expression();
            assertEquals('-', unary.op());
            assertTrue(unary.operand() instanceof Parser.BinaryNode, "power inside unary");
            assertEquals('^', ((Parser.BinaryNode) unary.operand()).op());
        });
        check("power is right associative", () -> {
            Parser.BinaryNode binary =
                    (Parser.BinaryNode) ((Parser.ExpressionStatement) parse("2 ^ 3 ^ 2").get(0))
                            .expression();
            assertEquals('^', binary.op());
            assertTrue(binary.right() instanceof Parser.BinaryNode, "right nested power");
            assertTrue(binary.left() instanceof Parser.NumberNode, "left is a number");
        });
        check("power right side takes unary", () -> {
            Parser.BinaryNode binary =
                    (Parser.BinaryNode) ((Parser.ExpressionStatement) parse("2 ^ -3").get(0))
                            .expression();
            assertTrue(binary.right() instanceof Parser.UnaryNode, "unary exponent");
        });
        check("variable position", () -> {
            Parser.BinaryNode binary =
                    (Parser.BinaryNode) ((Parser.ExpressionStatement) parse("1 + x").get(0))
                            .expression();
            Parser.VariableNode variable = (Parser.VariableNode) binary.right();
            assertEquals(5, variable.column());
        });
        check("operator position", () -> {
            Parser.BinaryNode binary =
                    (Parser.BinaryNode) ((Parser.ExpressionStatement) parse("1  +  2").get(0))
                            .expression();
            assertEquals(4, binary.column());
        });
        check("multiple statements",
                () -> assertEquals(4, parse("1; 2\n3 ;\n; 4").size()));
        check("assignment only at statement start", () -> {
            List<Parser.Statement> statements = parse("x = 1; x = x + 1");
            assertTrue(statements.get(0) instanceof Parser.Assignment, "first assignment");
            assertTrue(statements.get(1) instanceof Parser.Assignment, "second assignment");
        });
        check("variable without equals is an expression", () -> {
            Parser.Expression expression =
                    ((Parser.ExpressionStatement) parse("x").get(0)).expression();
            assertTrue(expression instanceof Parser.VariableNode, "variable node");
        });
    }

    private static void precedenceChecks() throws Exception {
        check("multiplication before addition",
                () -> assertEquals(List.of("7"), strings("1 + 2 * 3")));
        check("parentheses first",
                () -> assertEquals(List.of("9"), strings("(1 + 2) * 3")));
        check("subtraction is left associative",
                () -> assertEquals(List.of("3"), strings("10 - 4 - 3")));
        check("division is left associative",
                () -> assertEquals(List.of("2"), strings("20 / 5 / 2")));
        check("modulo", () -> assertEquals(List.of("2"), strings("17 % 5")));
        check("double negation", () -> assertEquals(List.of("3"), strings("--3")));
        check("mixed unary", () -> assertEquals(List.of("4"), strings("-+-4")));
        check("unary after multiply", () -> assertEquals(List.of("-6"), strings("2 * -3")));
        check("unary looser than power",
                () -> assertEquals(List.of("-4"), strings("-2 ^ 2")));
        check("parenthesised negative base",
                () -> assertEquals(List.of("4"), strings("(-2) ^ 2")));
        check("right associative power",
                () -> assertEquals(List.of("512"), strings("2 ^ 3 ^ 2")));
        check("decimal addition",
                () -> assertEquals(List.of("3.75"), strings("1.5 + 2.25")));
    }

    private static void syntaxErrorChecks() throws Exception {
        check("missing operand at end",
                () -> expectExpressionError("1 +", 1, 4, "unexpected end of input."));
        check("operator where operand expected",
                () -> expectExpressionError("1 + * 2", 1, 5, "unexpected '*'."));
        check("leading binary operator",
                () -> expectExpressionError("* 2", 1, 1, "unexpected '*'."));
        check("empty parentheses",
                () -> expectExpressionError("()", 1, 2, "unexpected ')'."));
        check("missing closing parenthesis at end",
                () -> expectExpressionError("(1 + 2", 1, 7,
                        "expected ')' but found end of input."));
        check("incomplete expression in parentheses",
                () -> expectExpressionError("(1 + 2 *", 1, 9, "unexpected end of input."));
        check("missing closing parenthesis before number",
                () -> expectExpressionError("(1 + 2 3)", 1, 8,
                        "expected ')' but found number '3'."));
        check("two expressions without separator",
                () -> expectExpressionError("1 2", 1, 3, "unexpected number '2'."));
        check("adjacent parentheses",
                () -> expectExpressionError("(1) (2)", 1, 5, "unexpected '('."));
        check("number followed by identifier",
                () -> expectExpressionError("2x", 1, 2, "unexpected identifier 'x'."));
        check("equals at statement start",
                () -> expectExpressionError("= 5", 1, 1, "unexpected '='."));
        check("assignment without expression",
                () -> expectExpressionError("x =", 1, 4, "unexpected end of input."));
        check("equals after an expression",
                () -> expectExpressionError("1 = 2", 1, 3, "unexpected '='."));
        check("chained assignment",
                () -> expectExpressionError("x = y = 2", 1, 7, "unexpected '='."));
        check("unbalanced closing parenthesis",
                () -> expectExpressionError("1 + 2)", 1, 6, "unexpected ')'."));
        check("newline ends an expression",
                () -> expectExpressionError("1 +\n2", 1, 4, "unexpected end of statement."));
        check("newline inside parentheses",
                () -> expectExpressionError("(1 +\n2)", 1, 5, "unexpected end of statement."));
        check("operator at start of second line",
                () -> expectExpressionError("1\n* 2", 2, 1, "unexpected '*'."));
        check("error on a later line",
                () -> expectExpressionError("1 + 2\n3 * )", 2, 5, "unexpected ')'."));
    }

    // -- evaluator ----------------------------------------------------------

    private static void evaluationChecks() throws Exception {
        check("basic arithmetic", () -> {
            assertEquals(List.of("3"), strings("1 + 2"));
            assertEquals(List.of("-3"), strings("7 - 10"));
            assertEquals(List.of("42"), strings("6 * 7"));
            assertEquals(List.of("0.125"), strings("1 / 8"));
            assertEquals(List.of("2"), strings("10 % 4"));
        });
        check("exact decimal arithmetic", () -> {
            assertEquals(List.of("0.3"), strings("0.1 + 0.2"));
            assertEquals(List.of("1.21"), strings("1.1 * 1.1"));
            assertEquals(List.of("0.000001"), strings("1 - 0.999999"));
            assertEquals(List.of("0.000001"), strings("0.000001 / 2"));
            assertEquals(List.of("-0.000001"), strings("-0.000001 / 2"));
        });
        check("division rounding", () -> {
            assertEquals(List.of("0.666667"), strings("2 / 3"));
            assertEquals(List.of("-0.666667"), strings("-2 / 3"));
        });
        check("modulo sign", () -> {
            assertEquals(List.of("1.5"), strings("7.5 % 2"));
            assertEquals(List.of("-1.5"), strings("-7.5 % 2"));
            assertEquals(List.of("1.5"), strings("7.5 % -2"));
            assertEquals(List.of("0"), strings("5 % 5"));
        });
        check("powers", () -> {
            assertEquals(List.of("1024"), strings("2 ^ 10"));
            assertEquals(List.of("0.5"), strings("2 ^ -1"));
            assertEquals(List.of("0.0625"), strings("4 ^ -2"));
            assertEquals(List.of("1"), strings("0 ^ 0"));
            assertEquals(List.of("-27"), strings("(-3) ^ 3"));
            assertEquals(List.of("6.25"), strings("2.5 ^ 2"));
            assertEquals(List.of("512"), strings("2 ^ 3 ^ 2"));
        });
        check("unary and limits", () -> {
            assertEquals(List.of("0"), strings("-0"));
            assertEquals(List.of("-5"), strings("-(2 + 3)"));
            assertEquals(List.of("7"), strings("+7"));
            assertEquals(List.of("1000000000000"), strings("1000000000000"));
            assertEquals(List.of("-1000000000000"), strings("-1000000000000"));
        });
        check("multiple results in order",
                () -> assertEquals(List.of("1", "5", "20"), strings("1; 2 + 3\n4 * 5")));
        check("assignment is silent", () -> {
            assertEquals(List.of(), strings("x = 5"));
            List<Long> out = new ArrayList<>();
            Evaluator evaluator = evaluateInto("x = 5; y = x * 2", out);
            assertEquals(List.of(), out);
            assertEquals(Map.of("x", 5 * Scaled.SCALE, "y", 10 * Scaled.SCALE),
                    evaluator.variables());
        });
        check("variables carry across statements",
                () -> assertEquals(List.of("10", "80"),
                        strings("x = 2; y = x ^ 3; y + x; x = 10; x * y")));
        check("variables in terms", () -> {
            Evaluator evaluator = evaluateInto(
                    "price = 12.5; count = 4; price * count", new ArrayList<>());
            assertEquals(List.of("12.5"), List.of(Scaled.format(evaluator.variables().get("price"))));
            assertEquals(List.of("4"), List.of(Scaled.format(evaluator.variables().get("count"))));
            assertEquals(List.of("50"), strings("price = 12.5; count = 4; price * count"));
        });
        check("assignment replaces value", () -> {
            Evaluator evaluator = evaluateInto("x = 1; x = 2; x", new ArrayList<>());
            assertEquals(2 * Scaled.SCALE, evaluator.variables().get("x"));
        });
        check("empty program", () -> {
            assertEquals(List.of(), evaluate(""));
            assertEquals(List.of(), evaluate(" ; ; \n"));
        });
    }

    private static void evaluationErrorChecks() throws Exception {
        check("undefined variable",
                () -> expectExpressionError("1 + foo", 1, 5, "undefined variable 'foo'."));
        check("undefined variable in assignment",
                () -> expectExpressionError("a = b", 1, 5, "undefined variable 'b'."));
        check("use before assignment",
                () -> expectExpressionError("x + 1; x = 2", 1, 1, "undefined variable 'x'."));
        check("division by zero",
                () -> expectExpressionError("1 / 0", 1, 3, "division by zero."));
        check("division by a computed zero",
                () -> expectExpressionError("1 / (2 - 2)", 1, 3, "division by zero."));
        check("modulo by a computed zero",
                () -> expectExpressionError("5 % (3 - 3)", 1, 3, "division by zero."));
        check("division by a decimal zero",
                () -> expectExpressionError("1 / 0.000000", 1, 3, "division by zero."));
        check("zero to a negative power",
                () -> expectExpressionError("0 ^ -1", 1, 3,
                        "zero cannot be raised to a negative exponent."));
        check("computed zero to a negative power",
                () -> expectExpressionError("(5 - 5) ^ -2", 1, 9,
                        "zero cannot be raised to a negative exponent."));
        check("fractional exponent",
                () -> expectExpressionError("4 ^ 0.5", 1, 3, "exponent must be an integer."));
        check("exponent too large",
                () -> expectExpressionError("2 ^ 1001", 1, 3,
                        "exponent is too large (limit 1000)."));
        check("negative exponent too large",
                () -> expectExpressionError("2 ^ -1001", 1, 3,
                        "exponent is too large (limit 1000)."));
        check("add overflow",
                () -> expectExpressionError("1000000000000 + 1", 1, 15,
                        "arithmetic overflow."));
        check("multiply overflow",
                () -> expectExpressionError("1000000000000 * 2", 1, 15,
                        "arithmetic overflow."));
        check("divide overflow",
                () -> expectExpressionError("1000000000000 / 0.001", 1, 15,
                        "arithmetic overflow."));
        check("power overflow",
                () -> expectExpressionError("2 ^ 100", 1, 3, "arithmetic overflow."));
        check("negative power overflow",
                () -> expectExpressionError("2 ^ -100", 1, 3, "arithmetic overflow."));
        check("left error is reported first",
                () -> expectExpressionError("1 / 0 + missing", 1, 3, "division by zero."));
        check("left undefined variable is reported first",
                () -> expectExpressionError("missing + 1 / 0", 1, 1,
                        "undefined variable 'missing'."));
        check("parse error wins over a runtime error",
                () -> expectExpressionError("1 / 0\n(2 +", 2, 5, "unexpected end of input."));
    }

    // -- report -------------------------------------------------------------

    private static void reportChecks() {
        check("text results one per line",
                () -> assertEquals("3\n0.5\n", Report.renderText(List.of("3", "0.5"))));
        check("empty text", () -> assertEquals("", Report.renderText(List.of())));
        check("json quote plain", () -> assertEquals("\"hello\"", Report.jsonQuote("hello")));
        check("json quote escapes",
                () -> assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c")));
        check("json quote control characters",
                () -> assertEquals("\"a\\nb\\tc\"", Report.jsonQuote("a\nb\tc")));
        check("json quote low control",
                () -> assertEquals("\"\\u0001\"", Report.jsonQuote("\u0001")));
        check("json quote keeps non ascii", () -> assertEquals("\"한글\"", Report.jsonQuote("한글")));
        check("json report", () -> {
            Map<String, String> variables = new TreeMap<>();
            variables.put("x", "3");
            variables.put("a", "-2");
            assertEquals("{\n"
                    + "  \"results\": [\n"
                    + "    \"3\",\n"
                    + "    \"0.5\"\n"
                    + "  ],\n"
                    + "  \"variables\": {\n"
                    + "    \"a\": \"-2\",\n"
                    + "    \"x\": \"3\"\n"
                    + "  }\n"
                    + "}\n", Report.renderJson(List.of("3", "0.5"), variables));
        });
        check("json report sorts names", () -> {
            Map<String, String> variables = new java.util.LinkedHashMap<>();
            variables.put("b", "2");
            variables.put("a", "1");
            variables.put("C", "3");
            String text = Report.renderJson(List.of(), variables);
            assertTrue(text.indexOf("\"C\"") < text.indexOf("\"a\""), "C before a");
            assertTrue(text.indexOf("\"a\"") < text.indexOf("\"b\""), "a before b");
        });
        check("json report empty", () ->
                assertEquals("{\n  \"results\": [],\n  \"variables\": {}\n}\n",
                        Report.renderJson(List.of(), Map.of())));
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliChecks() throws Exception {
        check("eval prints a result", () -> {
            CliResult result = runCli(new String[] {"-e", "1 + 2 * 3"});
            assertEquals(0, result.status());
            assertEquals("7\n", result.out());
            assertEquals("", result.err());
        });
        check("eval decimal", () -> {
            CliResult result = runCli(new String[] {"--eval", "0.1 + 0.2"});
            assertEquals("0.3\n", result.out());
        });
        check("eval equals form", () -> {
            CliResult result = runCli(new String[] {"--eval=5 * 5"});
            assertEquals("25\n", result.out());
        });
        check("repeated eval runs in order", () -> {
            CliResult result = runCli(new String[] {"-e", "x = 2", "-e", "x * 3"});
            assertEquals("6\n", result.out());
        });
        check("json output", () -> {
            CliResult result = runCli(new String[] {"--json", "-e", "x = 1.5; x * 2"});
            assertEquals(0, result.status());
            assertEquals("{\n"
                    + "  \"results\": [\n"
                    + "    \"3\"\n"
                    + "  ],\n"
                    + "  \"variables\": {\n"
                    + "    \"x\": \"1.5\"\n"
                    + "  }\n"
                    + "}\n", result.out());
            assertEquals("", result.err());
        });
        check("json with no results", () -> {
            CliResult result = runCli(new String[] {"--json", "-e", "x = 2"});
            assertEquals("{\n  \"results\": [],\n  \"variables\": {\n    \"x\": \"2\"\n  }\n}\n",
                    result.out());
        });
        check("stdin", () -> {
            CliResult result = runCli(new String[] {}, "2 + 3\n4 + 5\n");
            assertEquals("5\n9\n", result.out());
        });
        check("dash is stdin", () -> {
            CliResult result = runCli(new String[] {"-"}, "10 / 4");
            assertEquals("2.5\n", result.out());
        });
        check("empty input", () -> {
            CliResult result = runCli(new String[] {}, "  \n");
            assertEquals(0, result.status());
            assertEquals("", result.out());
        });
        check("crlf and bare cr", () -> {
            CliResult result = runCli(new String[] {}, "1\r\n2\r3");
            assertEquals("1\n2\n3\n", result.out());
        });
        check("bom is ignored", () -> {
            CliResult result = runCli(new String[] {}, new byte[] {
                (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, '1', ' ', '+', ' ', '1'});
            assertEquals("2\n", result.out());
        });
        check("file input", () -> {
            Path file = Files.createTempFile("expr", ".expr");
            try {
                Files.writeString(file, "x = 10; x / 4\n", StandardCharsets.UTF_8);
                CliResult result = runCli(new String[] {file.toString()});
                assertEquals(0, result.status());
                assertEquals("2.5\n", result.out());
            } finally {
                Files.deleteIfExists(file);
            }
        });
        check("option after file", () -> {
            Path file = Files.createTempFile("expr", ".expr");
            try {
                Files.writeString(file, "1 + 2", StandardCharsets.UTF_8);
                CliResult result = runCli(new String[] {file.toString(), "--json"});
                assertTrue(result.out().contains("\"3\""), result.out());
            } finally {
                Files.deleteIfExists(file);
            }
        });
        check("missing file", () -> {
            CliResult result = runCli(new String[] {"definitely-not-here.expr"});
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith(
                    "Error: cannot read 'definitely-not-here.expr':"), result.err());
        });
        check("invalid utf8", () -> {
            Path file = Files.createTempFile("expr", ".expr");
            try {
                Files.write(file, new byte[] {'1', ' ', '+', ' ', (byte) 0x80});
                CliResult result = runCli(new String[] {file.toString()});
                assertEquals(3, result.status());
                assertEquals("Error: '" + file + "' is not valid UTF-8 (byte offset 4).\n",
                        result.err());
            } finally {
                Files.deleteIfExists(file);
            }
        });
        check("syntax error message", () -> {
            CliResult result = runCli(new String[] {"-e", "1 + * 2"});
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <expr>: line 1, column 5: unexpected '*'.\n", result.err());
        });
        check("error position in multiline eval", () -> {
            CliResult result = runCli(new String[] {"-e", "1\n2 / 0"});
            assertEquals("Error: <expr>: line 2, column 3: division by zero.\n", result.err());
        });
        check("error position from stdin", () -> {
            CliResult result = runCli(new String[] {}, "1 +\n  @");
            assertEquals("Error: <stdin>: line 2, column 3: unexpected character '@'.\n",
                    result.err());
        });
        check("error counts code points", () -> {
            CliResult result = runCli(new String[] {"-e", "1 + ‘2’"});
            assertEquals("Error: <expr>: line 1, column 5: unexpected character '‘'.\n",
                    result.err());
        });
        check("undefined variable", () -> {
            CliResult result = runCli(new String[] {"-e", "total * 2"});
            assertEquals(3, result.status());
            assertEquals("Error: <expr>: line 1, column 1: undefined variable 'total'.\n",
                    result.err());
        });
        check("runtime error prints no partial output", () -> {
            CliResult result = runCli(new String[] {"-e", "1 + 1; 1 / 0; 5"});
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <expr>: line 1, column 10: division by zero.\n", result.err());
        });
        check("overflow error", () -> {
            CliResult result = runCli(new String[] {"-e", "1000000000000 * 2"});
            assertEquals(3, result.status());
            assertEquals("Error: <expr>: line 1, column 15: arithmetic overflow.\n",
                    result.err());
        });
        check("usage error", () -> {
            CliResult result = runCli(new String[] {"--bogus"});
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'exprcalc --help' for more information.\n", result.err());
        });
        check("missing option value", () -> {
            CliResult result = runCli(new String[] {"-e"});
            assertEquals(2, result.status());
            assertTrue(result.err().contains("option '-e' requires a value."), result.err());
        });
        check("file and eval conflict", () -> {
            CliResult result = runCli(new String[] {"a.expr", "-e", "1"});
            assertEquals(2, result.status());
            assertTrue(result.err().contains(
                    "an input file and --eval cannot be used together."), result.err());
        });
        check("too many files", () -> {
            CliResult result = runCli(new String[] {"a", "b"});
            assertEquals(2, result.status());
            assertTrue(result.err().contains("expected at most one input file, got 2."),
                    result.err());
        });
        check("help", () -> {
            CliResult result = runCli(new String[] {"--help"});
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });
        check("help after valid options", () -> {
            CliResult result = runCli(new String[] {"--json", "-h"});
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
        });
        check("double dash ends options", () -> {
            CliResult result = runCli(new String[] {"--", "-e"});
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read '-e':"), result.err());
        });
    }
}
