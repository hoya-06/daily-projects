import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Objects;

/**
 * Day 4 — tests for the parser, the number comparison, paths, the summary,
 * the reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out JsonReaderTest}; the process exits with status 1 if
 * anything fails.
 */
public final class JsonReaderTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();

    private JsonReaderTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    public static void main(String[] args) {
        parserChecks();
        numberChecks();
        pathChecks();
        summaryChecks();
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

    private static JsonNode parse(String text) throws Exception {
        return JsonParser.parse(text);
    }

    private static void expectJsonError(String text, String expected) throws Exception {
        try {
            JsonParser.parse(text);
        } catch (JsonException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the error <" + expected + ">");
    }

    private static void expectSyntaxError(String path, String expected) throws Exception {
        try {
            PathQuery.parse(path);
        } catch (PathQuery.SyntaxException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the path error <" + expected + ">");
    }

    private static void expectLookupError(JsonNode root, String path, String expected) throws Exception {
        List<PathQuery.Segment> segments = PathQuery.parse(path);
        try {
            PathQuery.lookup(root, segments, path);
        } catch (PathQuery.LookupException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the lookup error <" + expected + ">");
    }

    private record CliResult(int status, String out, String err) {
    }

    private static CliResult runCli(String[] args, byte[] stdin) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err, new ByteArrayInputStream(stdin));
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static CliResult runCli(String[] args, String stdin) {
        return runCli(args, stdin.getBytes(StandardCharsets.UTF_8));
    }

    private static CliResult runCli(String... args) {
        return runCli(args, new byte[0]);
    }

    private static final String SAMPLE = "{\"user\": {\"name\": \"안성호\"}, \"items\": [1, 2.5], \"ok\": true}";

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("number literal is kept", () ->
                assertEquals("123.4500", ((JsonNode.NumberNode) parse("123.4500")).literal()));
        check("negative number", () -> assertEquals("-7", ((JsonNode.NumberNode) parse("-7")).literal()));
        check("zero", () -> assertEquals("0", ((JsonNode.NumberNode) parse("0")).literal()));
        check("string is decoded", () -> assertEquals("hello", ((JsonNode.StringNode) parse("\"hello\"")).value()));
        check("true", () -> assertEquals(new JsonNode.BooleanNode(true), parse("true")));
        check("false", () -> assertEquals(new JsonNode.BooleanNode(false), parse("false")));
        check("null", () -> assertEquals(new JsonNode.NullNode(), parse("null")));
        check("surrounding whitespace", () ->
                assertEquals("42", ((JsonNode.NumberNode) parse(" \t\r\n 42 \r\n\t ")).literal()));
        check("empty input", () -> expectJsonError("",
                "line 1, column 1: unexpected end of input where a value was expected."));
        check("whitespace only input", () -> expectJsonError(" \n ",
                "line 2, column 2: unexpected end of input where a value was expected."));
        check("trailing content", () -> expectJsonError("1 2",
                "line 1, column 3: unexpected character '2' after the root value."));
        check("trailing content after string", () -> expectJsonError("\"a\" x",
                "line 1, column 5: unexpected character 'x' after the root value."));
        check("trailing content after true", () -> expectJsonError("truee",
                "line 1, column 5: unexpected character 'e' after the root value."));
        check("non-json whitespace", () -> expectJsonError("\u00a01",
                "line 1, column 1: expected a value, found '\u00a0'."));
        check("form feed is not whitespace", () -> expectJsonError("\u000c1",
                "line 1, column 1: expected a value, found U+000C."));
        check("unexpected character when value expected", () -> expectJsonError("{\"a\": }",
                "line 1, column 7: expected a value, found '}'."));
        check("broken true", () -> expectJsonError("tru", "line 1, column 1: invalid literal: expected 'true'."));
        check("broken true with character", () -> expectJsonError("trux", "line 1, column 1: invalid literal: expected 'true'."));
        check("broken false", () -> expectJsonError("fals", "line 1, column 1: invalid literal: expected 'false'."));
        check("broken null", () -> expectJsonError("nul", "line 1, column 1: invalid literal: expected 'null'."));
        check("true with wrong case", () -> expectJsonError("True", "line 1, column 1: expected a value, found 'T'."));

        check("valid numbers", () -> {
            String[] valid = {"0", "-0", "1", "-1", "10", "1234567890", "0.5", "-0.5", "1e3",
                    "1E3", "1e+3", "1e-3", "0.0e0", "123.456e-78"};
            for (String text : valid) {
                assertEquals(text, ((JsonNode.NumberNode) parse(text)).literal());
            }
        });
        check("leading zero", () -> expectJsonError("01",
                "line 1, column 2: invalid number: leading zeros are not allowed."));
        check("negative leading zero", () -> expectJsonError("-01",
                "line 1, column 3: invalid number: leading zeros are not allowed."));
        check("double zero", () -> expectJsonError("00",
                "line 1, column 2: invalid number: leading zeros are not allowed."));
        check("leading zero with fraction", () -> expectJsonError("00.5",
                "line 1, column 2: invalid number: leading zeros are not allowed."));
        check("number starting with dot", () -> expectJsonError(".5",
                "line 1, column 1: invalid number: a number cannot start with '.'."));
        check("leading plus", () -> expectJsonError("+1",
                "line 1, column 1: invalid number: a leading '+' is not allowed."));
        check("dot without fraction digit", () -> expectJsonError("1.",
                "line 1, column 3: invalid number: expected a digit after the decimal point."));
        check("dot followed by bracket", () -> expectJsonError("[1.]",
                "line 1, column 4: invalid number: expected a digit after the decimal point."));
        check("exponent without digits", () -> expectJsonError("1e",
                "line 1, column 3: invalid number: expected a digit in the exponent."));
        check("exponent sign without digits", () -> expectJsonError("1e+",
                "line 1, column 4: invalid number: expected a digit in the exponent."));
        check("minus without digits", () -> expectJsonError("-",
                "line 1, column 2: invalid number: expected a digit after '-'."));
        check("minus followed by letter", () -> expectJsonError("-a",
                "line 1, column 2: invalid number: expected a digit after '-'."));
        check("unicode digit is not a json digit", () -> expectJsonError("\u0661",
                "line 1, column 1: expected a value, found '\u0661'."));
        check("two numbers need a separator", () -> expectJsonError("[1 2]",
                "line 1, column 4: expected ',' or ']', found '2'."));
        check("second decimal point is after the root", () -> expectJsonError("1.2.3",
                "line 1, column 4: unexpected character '.' after the root value."));

        check("empty string", () -> assertEquals("", ((JsonNode.StringNode) parse("\"\"")).value()));
        check("simple escapes", () -> assertEquals("\"\\/\b\f\n\r\t",
                ((JsonNode.StringNode) parse("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"")).value()));
        check("unicode escape", () -> assertEquals("Aé",
                ((JsonNode.StringNode) parse("\"\\u0041\\u00e9\"")).value()));
        check("surrogate pair", () -> assertEquals("\uD83D\uDE00",
                ((JsonNode.StringNode) parse("\"\\uD83D\\uDE00\"")).value()));
        check("gothic surrogate pair", () -> assertEquals("\uD834\uDD1E",
                ((JsonNode.StringNode) parse("\"\\ud834\\udd1e\"")).value()));
        check("raw korean", () -> assertEquals("안성호", ((JsonNode.StringNode) parse("\"안성호\"")).value()));
        check("raw emoji", () -> assertEquals("😀", ((JsonNode.StringNode) parse("\"😀\"")).value()));
        check("escaped slash", () -> assertEquals("a/b", ((JsonNode.StringNode) parse("\"a\\/b\"")).value()));
        check("unterminated string", () -> expectJsonError("\"abc", "line 1, column 5: unterminated string."));
        check("unterminated after backslash", () -> expectJsonError("\"a\\", "line 1, column 4: unterminated string."));
        check("newline in string is rejected", () -> expectJsonError("\"a\nb\"",
                "line 1, column 3: control character U+000A must be escaped in a string."));
        check("tab in string is rejected", () -> expectJsonError("\"\t\"",
                "line 1, column 2: control character U+0009 must be escaped in a string."));
        check("nul in string is rejected", () -> expectJsonError("\"a\u0000b\"",
                "line 1, column 3: control character U+0000 must be escaped in a string."));
        check("invalid escape", () -> expectJsonError("\"\\x\"", "line 1, column 2: invalid escape sequence '\\x'."));
        check("invalid escape control character", () -> expectJsonError("\"\\\n\"",
                "line 1, column 2: invalid escape sequence: backslash followed by U+000A."));
        check("short unicode escape", () -> expectJsonError("\"\\u12\"",
                "line 1, column 2: invalid Unicode escape sequence."));
        check("non hex unicode escape", () -> expectJsonError("\"\\u12G4\"",
                "line 1, column 2: invalid Unicode escape sequence."));
        check("unpaired high surrogate", () -> expectJsonError("\"\\uD800\"",
                "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
        check("high surrogate followed by normal escape", () -> expectJsonError("\"\\uD800\\u0041\"",
                "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
        check("high surrogate followed by text", () -> expectJsonError("\"\\uD800x\"",
                "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
        check("high surrogate followed by two highs", () -> expectJsonError("\"\\uD800\\uD800\"",
                "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
        check("low surrogate alone", () -> expectJsonError("\"\\uDC00\"",
                "line 1, column 2: unpaired low surrogate in Unicode escape sequence."));
        check("bad hex in low surrogate", () -> expectJsonError("\"\\uD800\\uZZZZ\"",
                "line 1, column 8: invalid Unicode escape sequence."));

        check("empty object", () -> assertEquals(new JsonNode.ObjectNode(List.of()), parse("{}")));
        check("empty array", () -> assertEquals(new JsonNode.ArrayNode(List.of()), parse("[]")));
        check("object keeps order", () -> {
            JsonNode.ObjectNode node = (JsonNode.ObjectNode) parse("{\"b\": 2, \"a\": 1}");
            assertEquals("b", node.members().get(0).key());
            assertEquals("a", node.members().get(1).key());
            assertEquals("2", ((JsonNode.NumberNode) node.members().get(0).value()).literal());
        });
        check("array keeps order", () -> {
            JsonNode.ArrayNode node = (JsonNode.ArrayNode) parse("[3, 1, 2]");
            assertEquals("3", ((JsonNode.NumberNode) node.elements().get(0)).literal());
            assertEquals("2", ((JsonNode.NumberNode) node.elements().get(2)).literal());
        });
        check("nested document", () -> {
            JsonNode.ObjectNode node = (JsonNode.ObjectNode) parse("{\"a\": [1, {\"b\": true}, []]}");
            JsonNode.ArrayNode array = (JsonNode.ArrayNode) node.members().get(0).value();
            assertEquals(3, array.elements().size());
            assertEquals("1", ((JsonNode.NumberNode) array.elements().get(0)).literal());
            assertTrue(array.elements().get(1) instanceof JsonNode.ObjectNode, "second is an object");
            assertEquals(new JsonNode.ArrayNode(List.of()), array.elements().get(2));
        });
        check("whitespace between tokens", () ->
                assertEquals(2, ((JsonNode.ObjectNode) parse("{ \"a\" : [ 1 , 2 ] , \"b\" : null }")).members().size()));
        check("string keys", () -> {
            JsonNode.ObjectNode node = (JsonNode.ObjectNode) parse("{\"\": 1, \"a b\": 2, \"지점\": 3}");
            assertEquals("", node.members().get(0).key());
            assertEquals("a b", node.members().get(1).key());
            assertEquals("지점", node.members().get(2).key());
        });
        check("trailing comma in object", () -> expectJsonError("{\"a\": 1,}",
                "line 1, column 9: trailing comma in an object is not allowed."));
        check("comma first in object", () -> expectJsonError("{,}",
                "line 1, column 2: expected a member name or '}' in the object, found ','."));
        check("trailing comma in array", () -> expectJsonError("[1,]",
                "line 1, column 4: trailing comma in an array is not allowed."));
        check("double comma in array", () -> expectJsonError("[1,,2]",
                "line 1, column 4: expected a value, found ','."));
        check("missing colon", () -> expectJsonError("{\"a\" 1}",
                "line 1, column 6: expected ':', found '1'."));
        check("missing comma between members", () -> expectJsonError("{\"a\": 1 \"b\": 2}",
                "line 1, column 9: expected ',' or '}', found '\"'."));
        check("member name must be a string", () -> expectJsonError("{1: 2}",
                "line 1, column 2: expected a member name or '}' in the object, found '1'."));
        check("member name after comma must be a string", () -> expectJsonError("{\"a\": 1, 2: 3}",
                "line 1, column 10: expected a member name in the object, found '2'."));
        check("duplicate key", () -> expectJsonError("{\"a\": 1, \"a\": 2}",
                "line 1, column 10: duplicate key \"a\" in the object."));
        check("duplicate key after escape", () -> expectJsonError("{\"\\u0061\": 1, \"a\": 2}",
                "line 1, column 15: duplicate key \"a\" in the object."));
        check("duplicate key message escapes the key", () -> expectJsonError("{\"a\\\"b\": 1, \"a\\\"b\": 2}",
                "line 1, column 13: duplicate key \"a\\\"b\" in the object."));
        check("object eof after open", () -> expectJsonError("{",
                "line 1, column 2: unexpected end of input in an object."));
        check("object eof after comma", () -> expectJsonError("{\"a\": 1,",
                "line 1, column 9: unexpected end of input in an object."));
        check("object eof expecting colon", () -> expectJsonError("{\"a\"",
                "line 1, column 5: unexpected end of input, expected ':'."));
        check("object eof expecting value", () -> expectJsonError("{\"a\":",
                "line 1, column 6: unexpected end of input where a value was expected."));
        check("object eof expecting comma or close", () -> expectJsonError("{\"a\": 1",
                "line 1, column 8: unexpected end of input, expected ',' or '}'."));
        check("array eof after open", () -> expectJsonError("[",
                "line 1, column 2: unexpected end of input in an array."));
        check("array eof after comma", () -> expectJsonError("[1,",
                "line 1, column 4: unexpected end of input in an array."));
        check("array eof expecting comma or close", () -> expectJsonError("[1",
                "line 1, column 3: unexpected end of input, expected ',' or ']'."));
        check("unexpected character in array", () -> expectJsonError("[1}",
                "line 1, column 3: expected ',' or ']', found '}'."));

        check("line and column after lf", () -> expectJsonError("{\n  \"a\": 1,\n  \"b\": ?\n}",
                "line 3, column 8: expected a value, found '?'."));
        check("crlf counts as one line break", () -> expectJsonError("{\r\n  \"a\": 1,\r\n  \"b\": ?\r\n}",
                "line 3, column 8: expected a value, found '?'."));
        check("bare cr counts as a line break", () -> expectJsonError("{\r  \"a\": ?\r}",
                "line 2, column 8: expected a value, found '?'."));
        check("column counts code points", () -> expectJsonError("{\"한글\": ?}",
                "line 1, column 8: expected a value, found '?'."));
        check("column counts astral code points as one", () -> expectJsonError("{\"a😀\": ?}",
                "line 1, column 8: expected a value, found '?'."));
        check("eof position after newline", () -> expectJsonError("[\n",
                "line 2, column 1: unexpected end of input in an array."));

        check("leading bom is ignored", () ->
                assertEquals(new JsonNode.ArrayNode(List.of(new JsonNode.NumberNode("1"), new JsonNode.NumberNode("2"))),
                        parse("\uFEFF[1, 2]")));
        check("two boms are one too many", () -> expectJsonError("\uFEFF\uFEFF1",
                "line 1, column 1: expected a value, found '\uFEFF'."));
        check("bom inside a string is content", () -> assertEquals("\uFEFF",
                ((JsonNode.StringNode) parse("\"\uFEFF\"")).value()));
        check("bom only is empty", () -> expectJsonError("\uFEFF",
                "line 1, column 1: unexpected end of input where a value was expected."));
        check("maximum depth is accepted", () -> {
            String text = "[".repeat(JsonParser.MAX_DEPTH) + "]".repeat(JsonParser.MAX_DEPTH);
            assertTrue(parse(text) instanceof JsonNode.ArrayNode, "deep array parses");
        });
        check("depth over the limit is rejected", () -> expectJsonError(
                "[".repeat(JsonParser.MAX_DEPTH + 1) + "]".repeat(JsonParser.MAX_DEPTH + 1),
                "line 1, column " + (JsonParser.MAX_DEPTH + 1) + ": nesting is too deep (limit "
                        + JsonParser.MAX_DEPTH + ")."));
    }

    // -- numbers ------------------------------------------------------------

    private static long scaleValue(Numbers.SignedDecimal scale) {
        if (scale.sign() == 0) {
            return 0;
        }
        // Only used with small test exponents.
        return scale.sign() * Long.parseLong(scale.digits());
    }

    private static void numberChecks() {
        check("integer decomposition", () -> {
            Numbers.Decomposed d = Numbers.decompose("123");
            assertEquals(1, d.sign());
            assertEquals("123", d.digits());
            assertEquals(3L, scaleValue(d.scale()));
        });
        check("negative decomposition", () -> {
            Numbers.Decomposed d = Numbers.decompose("-12.50");
            assertEquals(-1, d.sign());
            assertEquals("125", d.digits());
            assertEquals(2L, scaleValue(d.scale()));
        });
        check("zero spellings", () -> {
            for (String text : new String[]{"0", "-0", "0.0", "-0.000", "0e10", "-0.0e-5"}) {
                Numbers.Decomposed d = Numbers.decompose(text);
                assertEquals(0, d.sign());
                assertEquals(new Numbers.SignedDecimal(0, ""), d.scale());
            }
        });
        check("trailing zeros move into scale", () -> {
            Numbers.Decomposed d = Numbers.decompose("1200");
            assertEquals("12", d.digits());
            assertEquals(4L, scaleValue(d.scale()));
        });
        check("fraction scale", () -> {
            Numbers.Decomposed d = Numbers.decompose("0.00120");
            assertEquals("12", d.digits());
            assertEquals(-2L, scaleValue(d.scale()));
        });
        check("exponent sign", () -> {
            assertEquals(4L, scaleValue(Numbers.decompose("1e+3").scale()));
            assertEquals(-2L, scaleValue(Numbers.decompose("1E-3").scale()));
        });
        check("huge exponent keeps every digit", () -> {
            Numbers.Decomposed d = Numbers.decompose("1e" + "9".repeat(40));
            assertEquals(new Numbers.SignedDecimal(1, "1" + "0".repeat(40)), d.scale());
            Numbers.Decomposed n = Numbers.decompose("1e-" + "9".repeat(40));
            assertEquals(new Numbers.SignedDecimal(-1, "9".repeat(39) + "8"), n.scale());
        });
        check("equal spellings", () -> {
            String[][] pairs = {{"1", "1.0"}, {"1", "1e0"}, {"0.1", "1e-1"}, {"100", "1e2"},
                    {"1.2300", "1.23"}, {"12e3", "12000"}, {"-1.5", "-15e-1"}};
            for (String[] pair : pairs) {
                assertEquals(0, Numbers.compareNumbers(pair[0], pair[1]));
            }
        });
        check("zero spellings are equal", () -> {
            assertEquals(0, Numbers.compareNumbers("0", "-0"));
            assertEquals(0, Numbers.compareNumbers("0.0", "0e5"));
            assertEquals(0, Numbers.compareNumbers("-0", "-0.0"));
        });
        check("ordering", () -> {
            assertEquals(-1, Numbers.compareNumbers("1", "2"));
            assertEquals(1, Numbers.compareNumbers("2", "1"));
            assertEquals(-1, Numbers.compareNumbers("-1", "1"));
            assertEquals(1, Numbers.compareNumbers("1", "-1"));
            assertEquals(-1, Numbers.compareNumbers("-2", "-1"));
            assertEquals(1, Numbers.compareNumbers("-1", "-2"));
        });
        check("decimal decides first", () -> {
            assertEquals(1, Numbers.compareNumbers("100", "99.999"));
            assertEquals(1, Numbers.compareNumbers("0.0001", "1e-5"));
            assertEquals(1, Numbers.compareNumbers("1e10", "9e9"));
        });
        check("same scale compares digits", () -> {
            assertEquals(-1, Numbers.compareNumbers("123", "124"));
            assertEquals(-1, Numbers.compareNumbers("123.45", "123.46"));
            assertEquals(1, Numbers.compareNumbers("1.0000000000000000001", "1.0"));
        });
        check("large exponents", () -> {
            assertEquals(1, Numbers.compareNumbers("1e400", "9.9e399"));
            assertEquals(-1, Numbers.compareNumbers("1e-400", "2e-400"));
            assertEquals(1, Numbers.compareNumbers("1e400", "1e-400"));
            assertEquals(-1, Numbers.compareNumbers("-1e400", "-1e-400"));
        });
        check("huge exponent digits", () -> {
            assertEquals(1, Numbers.compareNumbers("1e" + "9".repeat(30), "9e" + "9".repeat(29)));
            assertEquals(-1, Numbers.compareNumbers("-1e" + "9".repeat(30), "-9e" + "9".repeat(29)));
            assertEquals(-1, Numbers.compareNumbers("1e" + "9".repeat(30), "2e" + "9".repeat(30)));
        });
        check("huge negative exponents", () -> {
            assertEquals(-1, Numbers.compareNumbers("1e-" + "9".repeat(30), "2e-" + "9".repeat(30)));
            assertEquals(1, Numbers.compareNumbers("1e-" + "9".repeat(29), "1e-" + "9".repeat(30)));
        });
        check("huge exponents that differ by a little", () -> {
            assertEquals(1, Numbers.compareNumbers("1e1000000000000000001", "1e1000000000000000000"));
            assertEquals(0, Numbers.compareNumbers("10e1000000000000000000", "1e1000000000000000001"));
        });
        check("long fraction with exponent", () -> {
            assertEquals(0, Numbers.compareNumbers("1" + "0".repeat(20) + "e-20", "1"));
            assertEquals(-1, Numbers.compareNumbers("1" + "0".repeat(20) + "e-21", "1"));
        });
    }

    // -- paths --------------------------------------------------------------

    private static void pathChecks() {
        check("simple key path", () -> assertEquals(List.of(new PathQuery.Key("name")), PathQuery.parse("name")));
        check("nested keys path", () ->
                assertEquals(List.of(new PathQuery.Key("user"), new PathQuery.Key("name")), PathQuery.parse("user.name")));
        check("index at root", () -> assertEquals(List.of(new PathQuery.Index(2)), PathQuery.parse("[2]")));
        check("key then index then key", () -> assertEquals(
                List.of(new PathQuery.Key("items"), new PathQuery.Index(0), new PathQuery.Key("price")),
                PathQuery.parse("items[0].price")));
        check("consecutive indexes", () -> assertEquals(
                List.of(new PathQuery.Key("a"), new PathQuery.Index(0), new PathQuery.Index(1)),
                PathQuery.parse("a[0][1]")));
        check("index then key", () -> assertEquals(
                List.of(new PathQuery.Index(0), new PathQuery.Key("name")), PathQuery.parse("[0].name")));
        check("key may contain spaces and hangul", () ->
                assertEquals(List.of(new PathQuery.Key("첫 번째 값")), PathQuery.parse("첫 번째 값")));
        check("key may contain quotes", () ->
                assertEquals(List.of(new PathQuery.Key("a\"b")), PathQuery.parse("a\"b")));
        check("leading zeros in index", () -> assertEquals(
                List.of(new PathQuery.Key("a"), new PathQuery.Index(7)), PathQuery.parse("a[007]")));
        check("format segments round trip", () -> {
            assertEquals("items[0].price", PathQuery.formatSegments(PathQuery.parse("items[0].price")));
            assertEquals("[0].a[1]", PathQuery.formatSegments(PathQuery.parse("[0].a[1]")));
        });
        check("empty path", () -> expectSyntaxError("", "invalid path '': the path must not be empty."));
        check("leading dot", () -> expectSyntaxError(".a", "invalid path '.a': empty key at position 1."));
        check("trailing dot", () -> expectSyntaxError("a.", "invalid path 'a.': empty key at position 3."));
        check("double dot", () -> expectSyntaxError("a..b", "invalid path 'a..b': empty key at position 3."));
        check("dot before index", () -> expectSyntaxError("a.[0]", "invalid path 'a.[0]': empty key at position 3."));
        check("close bracket at start", () -> expectSyntaxError("]", "invalid path ']': unexpected ']' at position 1."));
        check("close bracket after key", () -> expectSyntaxError("a]", "invalid path 'a]': unexpected ']' at position 2."));
        check("key immediately after index", () ->
                expectSyntaxError("a[0]b", "invalid path 'a[0]b': unexpected 'b' at position 5."));
        check("unterminated index open only", () ->
                expectSyntaxError("a[", "invalid path 'a[': unterminated index at position 2."));
        check("unterminated index digits", () ->
                expectSyntaxError("a[12", "invalid path 'a[12': unterminated index at position 2."));
        check("empty index", () -> expectSyntaxError("a[]", "invalid path 'a[]': expected a digit at position 3."));
        check("non digit index", () -> expectSyntaxError("a[x]", "invalid path 'a[x]': expected a digit at position 3."));
        check("letter inside index", () ->
                expectSyntaxError("a[12x]", "invalid path 'a[12x]': unexpected 'x' in index at position 5."));
        check("index too large", () ->
                expectSyntaxError("a[2147483648]", "invalid path 'a[2147483648]': index is too large at position 3."));
        check("largest index is accepted", () -> assertEquals(
                List.of(new PathQuery.Key("a"), new PathQuery.Index(2147483647)), PathQuery.parse("a[2147483647]")));

        String sample = "{\"user\": {\"name\": \"안성호\", \"tags\": [\"a\", \"b\"]}, "
                + "\"items\": [{\"price\": 12.5}, {\"price\": 3}], \"ok\": true, \"none\": null}";
        check("root object key lookup", () -> {
            JsonNode root = parse(sample);
            assertEquals(new JsonNode.BooleanNode(true), PathQuery.lookup(root, PathQuery.parse("ok"), "ok"));
        });
        check("nested string lookup", () -> {
            JsonNode root = parse(sample);
            assertEquals(new JsonNode.StringNode("안성호"),
                    PathQuery.lookup(root, PathQuery.parse("user.name"), "user.name"));
        });
        check("array element lookup", () -> {
            JsonNode root = parse(sample);
            assertEquals(new JsonNode.StringNode("b"),
                    PathQuery.lookup(root, PathQuery.parse("user.tags[1]"), "user.tags[1]"));
        });
        check("number through object in array lookup", () -> {
            JsonNode root = parse(sample);
            assertEquals(new JsonNode.NumberNode("12.5"),
                    PathQuery.lookup(root, PathQuery.parse("items[0].price"), "items[0].price"));
        });
        check("null lookup", () -> {
            JsonNode root = parse(sample);
            assertEquals(new JsonNode.NullNode(),
                    PathQuery.lookup(root, PathQuery.parse("none"), "none"));
        });
        check("missing key", () -> {
            JsonNode root = parse(sample);
            expectLookupError(root, "user.age", "path 'user.age': key \"age\" was not found.");
        });
        check("key on array", () -> {
            JsonNode root = parse(sample);
            expectLookupError(root, "user.tags.name",
                    "path 'user.tags.name': cannot look up key \"name\" on a value of type array.");
        });
        check("key on string", () -> {
            JsonNode root = parse(sample);
            expectLookupError(root, "user.name.first",
                    "path 'user.name.first': cannot look up key \"first\" on a value of type string.");
        });
        check("index on object", () -> {
            JsonNode root = parse(sample);
            expectLookupError(root, "user[0]",
                    "path 'user[0]': cannot look up index [0] on a value of type object.");
        });
        check("index out of range", () -> {
            JsonNode root = parse(sample);
            expectLookupError(root, "items[2]",
                    "path 'items[2]': index 2 is out of range (array length 2).");
        });
        check("index out of range on empty array", () -> {
            JsonNode root = parse("[]");
            expectLookupError(root, "[0]", "path '[0]': index 0 is out of range (array length 0).");
        });
        check("missing key quotes special characters", () -> {
            JsonNode root = parse("{\"a\": 1}");
            expectLookupError(root, "b\"c", "path 'b\"c': key \"b\\\"c\" was not found.");
        });

        check("selected string prints decoded text", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("user.name"), "user.name");
            assertEquals("안성호\n", Report.renderSelected(node, false));
        });
        check("selected number prints its literal", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("items[0].price"), "items[0].price");
            assertEquals("12.5\n", Report.renderSelected(node, false));
        });
        check("selected boolean prints word", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("ok"), "ok");
            assertEquals("true\n", Report.renderSelected(node, false));
        });
        check("selected null prints word", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("none"), "none");
            assertEquals("null\n", Report.renderSelected(node, false));
        });
        check("selected object prints compact json", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("user"), "user");
            assertEquals("{\"name\":\"안성호\",\"tags\":[\"a\",\"b\"]}\n", Report.renderSelected(node, false));
        });
        check("selected array prints compact json", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("user.tags"), "user.tags");
            assertEquals("[\"a\",\"b\"]\n", Report.renderSelected(node, false));
        });
        check("json mode quotes a string", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("user.name"), "user.name");
            assertEquals("\"안성호\"\n", Report.renderSelected(node, true));
        });
        check("json mode keeps a number literal", () -> {
            JsonNode root = parse(sample);
            JsonNode node = PathQuery.lookup(root, PathQuery.parse("items[0].price"), "items[0].price");
            assertEquals("12.5\n", Report.renderSelected(node, true));
        });
        check("string with escape prints raw or quoted", () -> {
            JsonNode root = parse("\"line\\nbreak\"");
            assertEquals("line\nbreak\n", Report.renderSelected(root, false));
            assertEquals("\"line\\nbreak\"\n", Report.renderSelected(root, true));
        });
        check("compact json preserves key order", () -> {
            JsonNode root = parse("{\"b\": 1, \"a\": 2}");
            assertEquals("{\"b\":1,\"a\":2}\n", Report.renderSelected(root, false));
        });
    }

    // -- summary ------------------------------------------------------------

    private static TreeSummary.Summary summary(String text, String source) throws Exception {
        return TreeSummary.compute(parse(text), source);
    }

    private static void summaryChecks() {
        check("scalar root summary", () -> {
            TreeSummary.Summary s = summary("42", "doc.json");
            assertEquals("number", s.rootKind());
            assertEquals(1, s.nodes());
            assertEquals(1, s.counts()[3]);
        });
        check("counts for every kind", () -> {
            TreeSummary.Summary s = summary("{\"a\": [1, \"x\", true, null], \"b\": {\"c\": false}}", "doc.json");
            assertEquals("object", s.rootKind());
            assertEquals(8, s.nodes());
            int[] expected = {2, 1, 1, 1, 2, 1};
            for (int i = 0; i < expected.length; i++) {
                assertEquals(expected[i], s.counts()[i]);
            }
        });
        check("object keys are not counted as strings", () ->
                assertEquals(1, summary("{\"hello\": \"world\"}", "doc.json").counts()[2]));
        check("empty object summary", () -> {
            TreeSummary.Summary s = summary("{}", "doc.json");
            assertEquals(1, s.nodes());
            assertEquals(1, s.depth());
        });
        check("empty array summary", () -> {
            TreeSummary.Summary s = summary("[]", "doc.json");
            assertEquals(1, s.nodes());
            assertEquals(1, s.depth());
        });
        check("source is recorded", () ->
                assertEquals("samples/a.json", summary("1", "samples/a.json").source()));
        check("scalar depth is one", () -> assertEquals(1, summary("null", "d").depth()));
        check("one member depth", () -> assertEquals(2, summary("{\"a\": 1}", "d").depth()));
        check("nested depth", () -> assertEquals(4, summary("{\"a\": [1, {\"b\": \"x\"}]}", "d").depth()));
        check("deepest branch wins", () -> assertEquals(5, summary("[[1], [[[2]]], 3]", "d").depth()));
        check("no strings summary", () -> {
            TreeSummary.Summary s = summary("[1, true, null]", "d");
            assertEquals(null, s.longestLength());
            assertEquals(null, s.longestPreview());
        });
        check("picks the longest string", () -> {
            TreeSummary.Summary s = summary("[\"a\", \"abc\", \"ab\"]", "d");
            assertEquals(3, s.longestLength());
            assertEquals("abc", s.longestPreview());
        });
        check("tie keeps first in document order", () ->
                assertEquals("first", summary("{\"b\": \"first\", \"a\": \"other\"}", "d").longestPreview()));
        check("escapes are decoded before measuring", () -> {
            TreeSummary.Summary s = summary("\"a\\u0041b\"", "d");
            assertEquals(3, s.longestLength());
            assertEquals("aAb", s.longestPreview());
        });
        check("surrogate pair counts as one code point", () -> {
            TreeSummary.Summary s = summary("\"\\uD83D\\uDE00\\uD83D\\uDE00\"", "d");
            assertEquals(2, s.longestLength());
            assertEquals("😀😀", s.longestPreview());
        });
        check("korean counts code points", () -> assertEquals(3, summary("\"안성호\"", "d").longestLength()));
        check("empty string is a string", () -> {
            TreeSummary.Summary s = summary("\"\"", "d");
            assertEquals(0, s.longestLength());
            assertEquals("", s.longestPreview());
        });
        check("preview keeps a short string whole", () -> {
            String text = "a".repeat(TreeSummary.PREVIEW_LIMIT);
            assertEquals(text, summary("\"" + text + "\"", "d").longestPreview());
        });
        check("preview truncates with ellipsis", () -> {
            String text = "a".repeat(TreeSummary.PREVIEW_LIMIT + 5);
            TreeSummary.Summary s = summary("\"" + text + "\"", "d");
            assertEquals(TreeSummary.PREVIEW_LIMIT + 5, s.longestLength());
            assertEquals("a".repeat(TreeSummary.PREVIEW_LIMIT) + "…", s.longestPreview());
        });
        check("truncation counts code points", () -> {
            String text = "가".repeat(TreeSummary.PREVIEW_LIMIT + 1);
            assertEquals("가".repeat(TreeSummary.PREVIEW_LIMIT) + "…",
                    summary("\"" + text + "\"", "d").longestPreview());
        });
        check("no numbers summary", () -> {
            TreeSummary.Summary s = summary("[\"a\", null]", "d");
            assertEquals(null, s.minNumber());
            assertEquals(null, s.maxNumber());
        });
        check("single number is both", () -> {
            TreeSummary.Summary s = summary("-4.5", "d");
            assertEquals("-4.5", s.minNumber());
            assertEquals("-4.5", s.maxNumber());
        });
        check("min and max keep literal text", () -> {
            TreeSummary.Summary s = summary("[10, -2.50, 1e3, 0.5]", "d");
            assertEquals("-2.50", s.minNumber());
            assertEquals("1e3", s.maxNumber());
        });
        check("comparison is numeric not lexicographic", () -> {
            TreeSummary.Summary s = summary("[9, 10, 100, 2]", "d");
            assertEquals("2", s.minNumber());
            assertEquals("100", s.maxNumber());
        });
        check("negative decimal comparison", () -> {
            TreeSummary.Summary s = summary("[-0.0001, -0.001, -0.01]", "d");
            assertEquals("-0.01", s.minNumber());
            assertEquals("-0.0001", s.maxNumber());
        });
        check("equal values keep first literal", () -> {
            TreeSummary.Summary s = summary("[1.0, 1, 1e0]", "d");
            assertEquals("1.0", s.minNumber());
            assertEquals("1.0", s.maxNumber());
        });
        check("large exponent summary", () -> {
            TreeSummary.Summary s = summary("[9.9e399, 1e400]", "d");
            assertEquals("1e400", s.maxNumber());
        });
        check("zero spellings compare equal", () -> {
            TreeSummary.Summary s = summary("[-0, 0, 0.0]", "d");
            assertEquals("-0", s.minNumber());
            assertEquals("-0", s.maxNumber());
        });
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("quote plain", () -> assertEquals("\"hello\"", Report.jsonQuote("hello")));
        check("quote non-ascii stays readable", () -> assertEquals("\"안성호\"", Report.jsonQuote("안성호")));
        check("quote quote and backslash", () -> assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c")));
        check("quote named escapes", () -> assertEquals("\"\\b\\f\\n\\r\\t\"", Report.jsonQuote("\b\f\n\r\t")));
        check("quote other control characters", () ->
                assertEquals("\"\\u0000\\u0001\\u001f\"", Report.jsonQuote("\u0000\u0001\u001f")));
        check("quote del and slash are not escaped", () ->
                assertEquals("\"\u007f/\"", Report.jsonQuote("\u007f/")));
        check("compact object", () ->
                assertEquals("{\"a\":1,\"b\":2}", Report.renderCompact(parse("{\"a\": 1, \"b\": 2}"))));
        check("compact array", () -> assertEquals("[1,2,3]", Report.renderCompact(parse("[1, 2, 3]"))));
        check("compact nested", () -> assertEquals("{\"a\":[true,null,\"x\\ny\"]}",
                Report.renderCompact(parse("{\"a\": [true, null, \"x\\ny\"]}"))));
        check("compact keeps number literal", () -> assertEquals("1.50e+02", Report.renderCompact(parse("1.50e+02"))));
        check("compact string root", () -> assertEquals("\"a\\\"b\"", Report.renderCompact(parse("\"a\\\"b\""))));

        check("full text report", () -> {
            TreeSummary.Summary s = summary("{\"s\": \"hi\", \"n\": 1, \"b\": true, \"z\": null, \"a\": [2]}", "doc.json");
            String expected = "input         doc.json\n"
                    + "root          object\n"
                    + "depth         3\n"
                    + "nodes         7\n"
                    + "  object      1\n"
                    + "  array       1\n"
                    + "  string      1\n"
                    + "  number      2\n"
                    + "  boolean     1\n"
                    + "  null        1\n"
                    + "longestString 2  \"hi\"\n"
                    + "minNumber     1\n"
                    + "maxNumber     2\n";
            assertEquals(expected, Report.renderSummaryText(s));
        });
        check("text report without strings or numbers", () -> {
            TreeSummary.Summary s = summary("[true, null]", "<stdin>");
            String text = Report.renderSummaryText(s);
            assertTrue(text.contains("longestString -\n"), "longest dash");
            assertTrue(text.contains("minNumber     -\n"), "min dash");
            assertTrue(text.contains("maxNumber     -\n"), "max dash");
        });
        check("string with quotes is escaped in preview", () -> {
            TreeSummary.Summary s = summary("\"a\\\"b\"", "x.json");
            assertTrue(Report.renderSummaryText(s).contains("longestString 3  \"a\\\"b\"\n"), "escaped preview");
        });
        check("every line ends with newline", () -> {
            String text = Report.renderSummaryText(summary("1", "x.json"));
            assertTrue(text.endsWith("\n") && !text.endsWith("\n\n"), "single trailing newline");
        });
        check("full json report", () -> {
            TreeSummary.Summary s = summary(
                    "{\"a\": [1, \"hello\", true], \"b\": null, \"c\": {\"d\": 2.5}}", "samples/sample.json");
            String expected = "{\n"
                    + "  \"input\": \"samples/sample.json\",\n"
                    + "  \"root\": \"object\",\n"
                    + "  \"depth\": 3,\n"
                    + "  \"nodes\": 8,\n"
                    + "  \"counts\": {\"object\": 2, \"array\": 1, \"string\": 1, \"number\": 2, "
                    + "\"boolean\": 1, \"null\": 1},\n"
                    + "  \"longestString\": {\"length\": 5, \"preview\": \"hello\"},\n"
                    + "  \"minNumber\": \"1\",\n"
                    + "  \"maxNumber\": \"2.5\"\n"
                    + "}\n";
            assertEquals(expected, Report.renderSummaryJson(s));
        });
        check("json report nulls when absent", () -> {
            String text = Report.renderSummaryJson(summary("true", "x.json"));
            assertTrue(text.contains("  \"longestString\": null,\n"), "longest null");
            assertTrue(text.contains("  \"minNumber\": null,\n"), "min null");
            assertTrue(text.contains("  \"maxNumber\": null\n"), "max null");
        });
        check("json report quotes input name", () -> {
            String text = Report.renderSummaryJson(summary("1", "a \"b\".json"));
            assertTrue(text.contains("  \"input\": \"a \\\"b\\\".json\",\n"), "escaped input");
        });
        check("json report escapes preview", () -> {
            String text = Report.renderSummaryJson(summary("\"a\\nb\"", "x.json"));
            assertTrue(text.contains("\"preview\": \"a\\nb\""), "escaped preview");
        });
    }

    // -- cli ----------------------------------------------------------------

    private static void cliChecks() {
        check("stdin is the default source", () -> {
            CliResult result = runCli(new String[0], SAMPLE);
            assertEquals(0, result.status());
            assertTrue(result.out().contains("input         <stdin>\n"), "stdin name");
        });
        check("dash means stdin", () -> {
            CliResult result = runCli(new String[]{"-"}, SAMPLE);
            assertEquals(0, result.status());
            assertTrue(result.out().contains("root          object\n"), "root object");
        });
        check("empty stdin is a json error", () -> {
            CliResult result = runCli(new String[0], new byte[0]);
            assertEquals(3, result.status());
            assertEquals("Error: line 1, column 1: unexpected end of input where a value was expected.\n",
                    result.err());
        });
        check("invalid utf8 from stdin names the offset", () -> {
            CliResult result = runCli(new String[0], new byte[]{'[', '"', (byte) 0xff, '"', ']'});
            assertEquals(3, result.status());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 2).\n", result.err());
        });
        check("bom from stdin is accepted", () -> {
            CliResult result = runCli(new String[0], new byte[]{(byte) 0xef, (byte) 0xbb, (byte) 0xbf, '[', '1', ']'});
            assertEquals(0, result.status());
            assertTrue(result.out().contains("root          array\n"), "root array");
        });

        check("file is read", () -> {
            Path path = Files.createTempFile("jsonread-", ".json");
            try {
                Files.writeString(path, SAMPLE);
                CliResult result = runCli(new String[]{path.toString()});
                assertEquals(0, result.status());
                assertTrue(result.out().contains("input         " + path + "\n"), "path in report");
            } finally {
                Files.deleteIfExists(path);
            }
        });
        check("summary json", () -> {
            Path path = Files.createTempFile("jsonread-", ".json");
            try {
                Files.writeString(path, SAMPLE);
                CliResult result = runCli(new String[]{"--json", path.toString()});
                assertEquals(0, result.status());
                assertTrue(result.out().startsWith("{\n") && result.out().endsWith("}\n"), "json shape");
                assertTrue(result.out().contains("\"root\": \"object\""), "root key");
            } finally {
                Files.deleteIfExists(path);
            }
        });
        check("missing file", () -> {
            CliResult result = runCli(new String[]{"does-not-exist.json"});
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read 'does-not-exist.json':"), "missing file message");
        });
        check("directory", () -> {
            CliResult result = runCli(new String[]{System.getProperty("java.io.tmpdir")});
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read"), "directory message");
        });
        check("invalid utf8 in a file", () -> {
            Path path = Files.createTempFile("jsonread-", ".json");
            try {
                Files.write(path, new byte[]{'[', '"', (byte) 0xc3, '(', '"', ']'});
                CliResult result = runCli(new String[]{path.toString()});
                assertEquals(3, result.status());
                assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 2).\n", result.err());
            } finally {
                Files.deleteIfExists(path);
            }
        });
        check("bom in a file", () -> {
            Path path = Files.createTempFile("jsonread-", ".json");
            try {
                Files.write(path, new byte[]{(byte) 0xef, (byte) 0xbb, (byte) 0xbf, '{', '"', 'a', '"', ':', ' ', '1', '}'});
                CliResult result = runCli(new String[]{path.toString()});
                assertEquals(0, result.status());
                assertTrue(result.out().contains("  object      1\n"), "count line");
            } finally {
                Files.deleteIfExists(path);
            }
        });
        check("malformed json reports line and column", () -> {
            Path path = Files.createTempFile("jsonread-", ".json");
            try {
                Files.writeString(path, "{\n  \"a\": [1, 2,]\n}");
                CliResult result = runCli(new String[]{path.toString()});
                assertEquals(3, result.status());
                assertEquals("Error: line 2, column 14: trailing comma in an array is not allowed.\n",
                        result.err());
            } finally {
                Files.deleteIfExists(path);
            }
        });
        check("file after double dash", () -> {
            Path path = Files.createTempFile("jsonread-", ".json");
            try {
                Files.writeString(path, "[]");
                CliResult result = runCli(new String[]{"--", path.toString()});
                assertEquals(0, result.status());
                assertTrue(result.out().contains("input         " + path + "\n"), "path in report");
            } finally {
                Files.deleteIfExists(path);
            }
        });

        check("help goes to stdout and succeeds", () -> {
            CliResult result = runCli("--help");
            assertEquals(0, result.status());
            assertEquals("", result.err());
            assertTrue(result.out().startsWith("Usage: jsonread"), "usage line");
        });
        check("short help", () -> {
            CliResult result = runCli("-h");
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("Usage: jsonread"), "usage line");
        });
        check("help does not read input", () -> {
            CliResult result = runCli("--help", "does-not-exist.json");
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("Usage: jsonread"), "usage line");
        });
        check("path prints a string", () -> {
            CliResult result = runCli(new String[]{"--path", "user.name"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("안성호\n", result.out());
        });
        check("short path", () -> {
            CliResult result = runCli(new String[]{"-p", "items[1]"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("2.5\n", result.out());
        });
        check("path with equals sign", () -> {
            CliResult result = runCli(new String[]{"--path=ok"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("true\n", result.out());
        });
        check("path prints a container as compact json", () -> {
            CliResult result = runCli(new String[]{"--path", "user"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("{\"name\":\"안성호\"}\n", result.out());
        });
        check("path with json quotes a string", () -> {
            CliResult result = runCli(new String[]{"--path", "user.name", "--json"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("\"안성호\"\n", result.out());
        });
        check("path with json on a container", () -> {
            CliResult result = runCli(new String[]{"--path", "items", "--json"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("[1,2.5]\n", result.out());
        });
        check("repeated path uses the last one", () -> {
            CliResult result = runCli(new String[]{"-p", "user.name", "--path", "ok"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("true\n", result.out());
        });
        check("unknown option", () -> {
            CliResult result = runCli("--nope");
            assertEquals(2, result.status());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'jsonread --help' for more information.\n", result.err());
        });
        check("missing path value", () -> {
            CliResult result = runCli("--path");
            assertEquals(2, result.status());
            assertEquals("Error: option '--path' requires a value.\n"
                    + "Try 'jsonread --help' for more information.\n", result.err());
        });
        check("two input files", () -> {
            CliResult result = runCli("a.json", "b.json");
            assertEquals(2, result.status());
            assertEquals("Error: expected at most one input file, got 2.\n"
                    + "Try 'jsonread --help' for more information.\n", result.err());
        });
        check("invalid path is a usage error before input is read", () -> {
            CliResult result = runCli("--path", "a..b");
            assertEquals(2, result.status());
            assertEquals("Error: invalid path 'a..b': empty key at position 3.\n"
                    + "Try 'jsonread --help' for more information.\n", result.err());
        });
        check("empty path", () -> {
            CliResult result = runCli("--path", "");
            assertEquals(2, result.status());
            assertTrue(result.err().contains("Error: invalid path '': the path must not be empty."), "empty path");
        });
        check("missing key exits 2 without help hint", () -> {
            CliResult result = runCli(new String[]{"--path", "user.age"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: path 'user.age': key \"age\" was not found.\n", result.err());
        });
        check("index out of range exits 2", () -> {
            CliResult result = runCli(new String[]{"--path", "items[9]"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: path 'items[9]': index 9 is out of range (array length 2).\n", result.err());
        });
        check("wrong type exits 2", () -> {
            CliResult result = runCli(new String[]{"--path", "user.name.x"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: path 'user.name.x': cannot look up key \"x\" on a value of type string.\n",
                    result.err());
        });
        check("json error wins over a missing path", () -> {
            CliResult result = runCli(new String[]{"--path", "user.age"}, "{bad}");
            assertEquals(3, result.status());
            assertTrue(result.err().contains("Error: line 1, column 2:"), "json error first");
        });
    }
}
