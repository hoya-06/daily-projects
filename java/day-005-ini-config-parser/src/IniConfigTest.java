import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;

/**
 * Day 5 — tests for values, the line grammar, merging, queries, the summary, the
 * reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so the
 * project builds with nothing but a JDK. Run with
 * {@code java -cp out IniConfigTest}; the process exits with status 1 if
 * anything fails.
 */
public final class IniConfigTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();

    private static final String SOURCE = "config.ini";

    private IniConfigTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    public static void main(String[] args) throws IOException {
        valueChecks();
        lineChecks();
        pairChecks();
        sectionChecks();
        keyErrorChecks();
        quoteChecks();
        positionChecks();
        configChecks();
        queryChecks();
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

    private static IniParser.Document parse(String text) throws Exception {
        return IniParser.parse(text, SOURCE);
    }

    /** The assignments as {@code section|key|kind|text} lines, in file order. */
    private static List<String> view(String text) throws Exception {
        List<String> lines = new ArrayList<>();
        for (IniParser.Assignment assignment : parse(text).assignments()) {
            lines.add(assignment.section() + "|" + assignment.key() + "|"
                    + assignment.value().kind().label() + "|" + assignment.value().text());
        }
        return lines;
    }

    private static void expectError(String text, String expected) throws Exception {
        try {
            parse(text);
        } catch (IniException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the error <" + expected + ">");
    }

    private static void expectError(String text, String source, String expected) throws Exception {
        try {
            IniParser.parse(text, source);
        } catch (IniException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the error <" + expected + ">");
    }

    private static Config config(String text) throws Exception {
        return Config.merge(List.of(parse(text)));
    }

    private static Config mergeAll(String... texts) throws Exception {
        List<IniParser.Document> documents = new ArrayList<>();
        for (int index = 0; index < texts.length; index++) {
            documents.add(IniParser.parse(texts[index], "config" + (index + 1) + ".ini"));
        }
        return Config.merge(documents);
    }

    private static List<String> mergedView(Config config) {
        List<String> lines = new ArrayList<>();
        for (var pair : config.keys()) {
            lines.add(pair.getKey() + "|" + pair.getValue().name() + "|"
                    + pair.getValue().value().text());
        }
        return lines;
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

    private static final String SAMPLE = "name = demo\n[server]\nport = 8080\ndebug = true\n";

    // -- values -------------------------------------------------------------

    private static void valueChecks() {
        check("integer literals", () -> {
            for (String text : new String[] {"0", "-0", "+17", "-17", "42",
                    "123456789012345678901234567890"}) {
                assertTrue(Value.isIntegerLiteral(text), "not an integer: " + text);
            }
        });
        check("leading zeros are not integers", () -> {
            assertTrue(!Value.isIntegerLiteral("007"), "007");
            assertTrue(!Value.isIntegerLiteral("00"), "00");
        });
        check("signs alone are not integers", () -> {
            for (String text : new String[] {"", "-", "+", "--1", "1-", "-+1"}) {
                assertTrue(!Value.isIntegerLiteral(text), text);
            }
        });
        check("non-ASCII digits are text", () -> {
            assertTrue(!Value.isIntegerLiteral("١٢٣"), "arabic digits");
        });
        check("a space inside is text", () -> assertTrue(!Value.isIntegerLiteral("4 2"), "4 2"));
        check("decimal literals", () -> {
            for (String text : new String[] {"1.5", "-0.25", "+2.75", "1.00", "0.0", "-0.0"}) {
                assertTrue(Value.isDecimalLiteral(text), "not a decimal: " + text);
            }
        });
        check("a point needs digits on both sides", () -> {
            for (String text : new String[] {".5", "1.", ".", "+.5"}) {
                assertTrue(!Value.isDecimalLiteral(text), text);
            }
        });
        check("exponents are text", () -> {
            assertTrue(!Value.isDecimalLiteral("1e3"), "1e3");
            assertTrue(!Value.isDecimalLiteral("1.5e3"), "1.5e3");
        });
        check("two points are text", () -> assertTrue(!Value.isDecimalLiteral("1.2.3"), "1.2.3"));
        check("leading zeros are not decimals", () -> {
            assertTrue(!Value.isDecimalLiteral("01.5"), "01.5");
        });
        check("lower case words are booleans", () -> {
            assertEquals(Value.Kind.BOOLEAN, Value.infer("true").kind());
            assertEquals(Value.Kind.BOOLEAN, Value.infer("false").kind());
        });
        check("other cases are strings", () -> {
            for (String text : new String[] {"True", "TRUE", "False", "yes", "no", "on"}) {
                assertEquals(Value.Kind.STRING, Value.infer(text).kind());
            }
        });
        check("empty text is a string", () -> assertEquals(Value.Kind.STRING, Value.infer("").kind()));
        check("text stays text", () -> {
            for (String text : new String[] {"8kb", "1 000", "postgresql", "/var/www"}) {
                assertEquals(Value.Kind.STRING, Value.infer(text).kind());
            }
        });
        check("quoted values are always strings", () -> {
            assertEquals(Value.Kind.STRING, Value.string("123").kind());
            assertEquals(Value.Kind.STRING, Value.string("true").kind());
        });
        check("inference keeps the written text", () -> {
            assertEquals("-0.500", Value.infer("-0.500").text());
            assertEquals("+7", Value.infer("+7").text());
        });
        check("kind labels are in report order", () -> {
            assertEquals("integer", Value.Kind.INTEGER.label());
            assertEquals("decimal", Value.Kind.DECIMAL.label());
            assertEquals("boolean", Value.Kind.BOOLEAN.label());
            assertEquals("string", Value.Kind.STRING.label());
        });
    }

    // -- lines --------------------------------------------------------------

    private static void lineChecks() {
        check("lf lines", () -> assertEquals(List.of("a", "b"), IniParser.splitLines("a\nb")));
        check("crlf lines", () -> assertEquals(List.of("a", "b"), IniParser.splitLines("a\r\nb")));
        check("bare cr lines", () -> assertEquals(List.of("a", "b"), IniParser.splitLines("a\rb")));
        check("mixed terminators", () -> assertEquals(List.of("a", "b", "c", "d"),
                IniParser.splitLines("a\r\nb\nc\rd")));
        check("a trailing terminator adds no line", () ->
                assertEquals(List.of("a"), IniParser.splitLines("a\n")));
        check("a double terminator adds an empty line", () ->
                assertEquals(List.of("a", ""), IniParser.splitLines("a\n\n")));
        check("empty text has no lines", () ->
                assertEquals(List.of(), IniParser.splitLines("")));
        check("a line without a terminator is kept", () ->
                assertEquals(List.of("a=1"), IniParser.splitLines("a=1")));
        check("terminator only", () -> assertEquals(List.of(""), IniParser.splitLines("\n")));
    }

    // -- pairs --------------------------------------------------------------

    private static void pairChecks() {
        check("global pair", () -> assertEquals(List.of("|name|string|demo"), view("name = demo")));
        check("blanks around a pair", () ->
                assertEquals(List.of("|name|string|demo"), view("\t name \t = \t demo \t ")));
        check("empty value", () -> assertEquals(List.of("|name|string|"), view("name =")));
        check("blanks only as a value", () ->
                assertEquals(List.of("|name|string|"), view("name =   ")));
        check("a quoted space is a value", () ->
                assertEquals(List.of("|name|string| "), view("name = \" \"")));
        check("types in one file", () -> assertEquals(
                List.of("|a|integer|1", "|b|decimal|2.5", "|c|boolean|true", "|d|string|text"),
                view("a = 1\nb = 2.5\nc = true\nd = text")));
        check("equals inside a value", () ->
                assertEquals(List.of("|query|string|a=b"), view("query = a=b")));
        check("hash inside a value", () ->
                assertEquals(List.of("|note|string|#1 rule"), view("note = #1 rule")));
        check("semicolon inside a value", () ->
                assertEquals(List.of("|note|string|a;b"), view("note = a;b")));
        check("korean key and value", () ->
                assertEquals(List.of("|이름|string|안성호"), view("이름 = 안성호")));
        check("columns count code points", () -> {
            List<IniParser.Assignment> assignments = parse("이름 = 1\n  나이 = 2").assignments();
            assertEquals(1, assignments.get(0).column());
            assertEquals(3, assignments.get(1).column());
        });
        check("positions of each line", () -> {
            List<IniParser.Assignment> assignments = parse("a = 1\n\n  b = 2").assignments();
            assertEquals(1, assignments.get(0).line());
            assertEquals(3, assignments.get(1).line());
            assertEquals(3, assignments.get(1).column());
        });
        check("symbols in a key", () ->
                assertEquals(List.of("|a-b_c$1|integer|5"), view("a-b_c$1 = 5")));
        check("an internal tab in a bare value", () ->
                assertEquals(List.of("|a|string|x\ty"), view("a = x\ty")));
        check("comments are ignored", () ->
                assertEquals(List.of(), view("# a = 1\n; a = 1\n   # a = 1\n\t; b = 2")));
        check("blank lines are ignored", () -> assertEquals(List.of(), view("\n   \n\t\n")));
        check("comment content is not parsed", () ->
                assertEquals(List.of(), view("# [unclosed = \"comment")));
    }

    // -- sections -----------------------------------------------------------

    private static void sectionChecks() {
        check("a header switches section", () ->
                assertEquals(List.of("|a|integer|1", "server|b|integer|2"),
                        view("a = 1\n[server]\nb = 2")));
        check("an indented header", () ->
                assertEquals(List.of("server|port|integer|80"), view("  [server]\n  port = 80")));
        check("the header name is trimmed", () ->
                assertEquals(List.of("server|x|integer|1"), view("[  server  ]\nx = 1")));
        check("a header name with spaces", () ->
                assertEquals(List.of("my server|x|integer|1"), view("[my server]\nx = 1")));
        check("a header name with dots", () ->
                assertEquals(List.of("db.local|host|string|x"), view("[db.local]\nhost = x")));
        check("a header name in korean", () ->
                assertEquals(List.of("설정|x|integer|1"), view("[설정]\nx = 1")));
        check("an empty section holds nothing", () ->
                assertEquals(List.of("next|k|integer|1"), view("[empty]\n[next]\nk = 1")));
        check("keys before the first header are global", () ->
                assertEquals("", parse("a = 1\n[s]\nb = 2").assignments().get(0).section()));
        check("missing closing bracket", () -> expectError("[server\nx = 1",
                "config.ini: line 1, column 1: section header is missing its closing ']'."));
        check("empty section name", () -> expectError("[]",
                "config.ini: line 1, column 1: section header has an empty name."));
        check("a section name of blanks", () -> expectError("[   ]",
                "config.ini: line 1, column 1: section header has an empty name."));
        check("text after a header", () -> expectError("[server] extra",
                "config.ini: line 1, column 10: unexpected text after a section header."));
        check("a comment after a header is text", () -> expectError("[server] # main",
                "config.ini: line 1, column 10: unexpected text after a section header."));
        check("a duplicate section", () -> expectError("[server]\na = 1\n[server]",
                "config.ini: line 3, column 1: section \"server\" is already defined."));
        check("a control character in a section name", () -> expectError("[ser\u0001ver]",
                "config.ini: line 1, column 5: invalid control character U+0001 in a section "
                        + "name."));
        check("the second bracket closes the header", () -> expectError("[a]b]",
                "config.ini: line 1, column 4: unexpected text after a section header."));
    }

    // -- key errors ---------------------------------------------------------

    private static void keyErrorChecks() {
        check("a line without '='", () -> expectError("justtext",
                "config.ini: line 1, column 1: a key/value line needs an '='."));
        check("a line without '=' when indented", () -> expectError("  justtext",
                "config.ini: line 1, column 3: a key/value line needs an '='."));
        check("a missing key", () -> expectError(" = 1",
                "config.ini: line 1, column 2: missing key before '='."));
        check("a space inside a key", () -> expectError("a b = 1",
                "config.ini: line 1, column 2: whitespace is not allowed inside a key."));
        check("a closing bracket in a key", () -> expectError("a] = 1",
                "config.ini: line 1, column 2: a key must not contain ']'."));
        check("an opening bracket in a key", () -> expectError("a[ = 1",
                "config.ini: line 1, column 2: a key must not contain '['."));
        check("a dot in a key", () -> expectError("a.b = 1",
                "config.ini: line 1, column 2: a key must not contain '.'."));
        check("a control character in a key", () -> expectError("a\u0001b = 1",
                "config.ini: line 1, column 2: invalid control character U+0001 in a key."));
        check("a duplicate key in a section", () -> expectError("[s]\nport = 1\nport = 2",
                "config.ini: line 3, column 1: duplicate key \"port\" in section \"s\"."));
        check("a duplicate key in the global section", () -> expectError("port = 1\nport = 2",
                "config.ini: line 2, column 1: duplicate key \"port\" in the global section."));
        check("the same key in two sections is fine", () ->
                assertEquals(List.of("a|k|integer|1", "b|k|integer|2"),
                        view("[a]\nk = 1\n[b]\nk = 2")));
        check("a duplicate key when indented", () -> {
            try {
                parse("  port = 1\n  port = 2");
            } catch (IniException e) {
                assertTrue(e.getMessage().startsWith("config.ini: line 2, column 3:"),
                        e.getMessage());
                return;
            }
            throw new AssertionError("expected an error");
        });
    }

    // -- quoted values ------------------------------------------------------

    private static void quoteChecks() {
        check("double quoted text", () ->
                assertEquals(List.of("|a|string|hello world"), view("a = \"hello world\"")));
        check("a quoted number stays a string", () ->
                assertEquals(List.of("|a|string|123"), view("a = \"123\"")));
        check("simple escapes", () ->
                assertEquals(List.of("|a|string|x\n\ty\\z\"q\u0000"),
                        view("a = \"x\\n\\ty\\\\z\\\"q\\0\"")));
        check("an escaped apostrophe", () ->
                assertEquals(List.of("|a|string|it's"), view("a = \"it\\'s\"")));
        check("a unicode escape", () ->
                assertEquals(List.of("|a|string|안"), view("a = \"\\uc548\"")));
        check("a surrogate pair escape", () ->
                assertEquals(List.of("|a|string|😀"), view("a = \"\\ud83d\\ude00\"")));
        check("single quoted text is literal", () ->
                assertEquals(List.of("|a|string|C:\\Temp\\new"), view("a = 'C:\\Temp\\new'")));
        check("single quotes may hold a double quote", () ->
                assertEquals(List.of("|a|string|say \"hi\""), view("a = 'say \"hi\"'")));
        check("double quotes may hold an apostrophe", () ->
                assertEquals(List.of("|a|string|it's"), view("a = \"it's\"")));
        check("blanks after a closing quote", () ->
                assertEquals(List.of("|a|string|x"), view("a = \"x\"   ")));
        check("text after a closing quote", () -> expectError("a = \"x\" y",
                "config.ini: line 1, column 9: unexpected text after a closing quote."));
        check("an unterminated double quote", () -> expectError("a = \"x",
                "config.ini: line 1, column 5: unterminated string."));
        check("an unterminated single quote", () -> expectError("a = 'x",
                "config.ini: line 1, column 5: unterminated string."));
        check("an unknown escape", () -> expectError("a = \"x\\qy\"",
                "config.ini: line 1, column 7: unknown escape '\\q'."));
        check("an escape at the end of a line", () -> expectError("a = \"x\\",
                "config.ini: line 1, column 7: unterminated string."));
        check("a short unicode escape", () -> expectError("a = \"\\u12\"",
                "config.ini: line 1, column 6: an escape needs four hexadecimal digits: "
                        + "'\\uXXXX'."));
        check("a non-hex digit in a unicode escape", () -> expectError("a = \"\\u12g4\"",
                "config.ini: line 1, column 6: an escape needs four hexadecimal digits: "
                        + "'\\uXXXX'."));
        check("a high surrogate alone", () -> expectError("a = \"\\ud83d\"",
                "config.ini: line 1, column 6: a high surrogate escape must be followed by a "
                        + "low surrogate escape."));
        check("a high surrogate then a plain escape", () -> expectError("a = \"\\ud83d\\u0041\"",
                "config.ini: line 1, column 6: a high surrogate escape must be followed by a "
                        + "low surrogate escape."));
        check("a lone low surrogate", () -> expectError("a = \"\\ude00\"",
                "config.ini: line 1, column 6: a low surrogate escape must follow a high "
                        + "surrogate escape."));
        check("a tab inside a quoted string", () -> expectError("a = \"x\ty\"",
                "config.ini: line 1, column 7: invalid control character U+0009 inside a "
                        + "string."));
        check("a control character in a single quoted string", () -> expectError("a = 'x\u0001y'",
                "config.ini: line 1, column 7: invalid control character U+0001 inside a "
                        + "string."));
        check("a control character in a bare value", () -> expectError("a = x\u0001y",
                "config.ini: line 1, column 6: invalid control character U+0001 inside a "
                        + "value."));
        check("a quote inside a bare value is text", () ->
                assertEquals(List.of("|a|string|x\"y"), view("a = x\"y")));
    }

    // -- positions ----------------------------------------------------------

    private static void positionChecks() {
        check("lines are counted across crlf", () -> expectError("a = 1\r\n[b\r\nx = 2",
                "config.ini: line 2, column 1: section header is missing its closing ']'."));
        check("columns are counted in code points", () -> expectError("이름 = 1\n  이 = 2\n  이 = 3",
                "config.ini: line 3, column 3: duplicate key \"이\" in the global section."));
        check("an error on line two", () -> expectError("a = 1\nb c = 2",
                "config.ini: line 2, column 2: whitespace is not allowed inside a key."));
        check("another file name", () -> expectError("[a\n", "local.ini",
                "local.ini: line 1, column 1: section header is missing its closing ']'."));
    }

    // -- merging ------------------------------------------------------------

    private static void configChecks() {
        check("sources are recorded", () ->
                assertEquals(List.of("config1.ini", "config2.ini"),
                        mergeAll("a = 1", "b = 2").sources()));
        check("keys keep file order", () ->
                assertEquals(List.of("|b|2", "|a|1"), mergedView(mergeAll("b = 2\na = 1"))));
        check("section order follows first appearance", () -> {
            List<String> names = new ArrayList<>();
            for (Config.Section section : mergeAll("[z]\nk = 1\n[a]\nk = 2\n[m]\nk = 3")
                    .namedSections()) {
                names.add(section.name());
            }
            assertEquals(List.of("z", "a", "m"), names);
        });
        check("key count", () -> assertEquals(3, mergeAll("[a]\nx = 1\ny = 2\n[b]\nz = 3")
                .keyCount()));
        check("an empty configuration", () -> {
            Config config = mergeAll("");
            assertEquals(0, config.keys().size());
            assertEquals(0, config.keyCount());
            assertEquals(0, config.namedSections().size());
        });
        check("a section without keys does not exist", () -> {
            Config config = mergeAll("[empty]\n");
            assertTrue(config.section("empty") == null, "empty section exists");
            assertEquals(0, config.namedSections().size());
        });
        check("the global section is unnamed", () -> {
            Config config = mergeAll("a = 1");
            assertTrue(config.section("") != null, "no global section");
            assertTrue(config.section("global") == null, "a section named global exists");
        });
        check("a later layer replaces a value", () ->
                assertEquals(List.of("server|port|9090"),
                        mergedView(mergeAll("[server]\nport = 8080", "[server]\nport = 9090"))));
        check("one override", () -> assertEquals(1, mergeAll("a = 1", "a = 2").overrides()));
        check("each replacement counts once", () ->
                assertEquals(2, mergeAll("a = 1", "a = 2", "a = 3").overrides()));
        check("a new key is not an override", () ->
                assertEquals(0, mergeAll("a = 1", "b = 2").overrides()));
        check("an overridden key keeps its place", () ->
                assertEquals(List.of("s|a|1", "s|b|9", "s|c|3"),
                        mergedView(mergeAll("[s]\na = 1\nb = 2", "[s]\nb = 9\nc = 3"))));
        check("a later layer can add a section", () -> {
            List<String> names = new ArrayList<>();
            for (Config.Section section : mergeAll("[a]\nx = 1", "[b]\ny = 2").namedSections()) {
                names.add(section.name());
            }
            assertEquals(List.of("a", "b"), names);
        });
        check("a later layer can add global keys", () -> {
            Config config = mergeAll("[a]\nx = 1", "g = 2");
            assertEquals(List.of("|g|2", "a|x|1"), mergedView(config));
            assertEquals("", config.orderedSections().get(0).name());
        });
        check("the type can change between layers", () ->
                assertEquals(Value.Kind.BOOLEAN,
                        mergeAll("a = 1", "a = true").section("").find("a").value().kind()));
        check("three layers keep the last value", () ->
                assertEquals(List.of("|a|two", "|b|three"),
                        mergedView(mergeAll("a = one", "a = two", "b = three"))));
        check("type counts", () -> {
            int[] counts = mergeAll("a = 1\nb = 2.5\nc = true").typeCounts();
            assertEquals(1, counts[Value.Kind.INTEGER.ordinal()]);
            assertEquals(1, counts[Value.Kind.DECIMAL.ordinal()]);
            assertEquals(1, counts[Value.Kind.BOOLEAN.ordinal()]);
            assertEquals(0, counts[Value.Kind.STRING.ordinal()]);
        });
        check("an override changes the counted kind", () -> {
            int[] counts = mergeAll("a = 1", "a = text").typeCounts();
            assertEquals(0, counts[Value.Kind.INTEGER.ordinal()]);
            assertEquals(1, counts[Value.Kind.STRING.ordinal()]);
        });
        check("a key path for the global section", () ->
                assertEquals("port", Summary.keyPath("", "port")));
        check("a key path for a section", () ->
                assertEquals("server.port", Summary.keyPath("server", "port")));
        check("a key path for a section with dots", () ->
                assertEquals("db.local.host", Summary.keyPath("db.local", "host")));
    }

    // -- queries ------------------------------------------------------------

    private static final String QUERY_SAMPLE = "name = demo\n[server]\nport = 8080\nhost = 0.0.0.0\n"
            + "[db.local]\nhost = localhost\n[db]\nhost = shadowed\n";

    private static void expectQuerySyntax(String text, String expected) throws Exception {
        try {
            Query.check(text);
        } catch (Query.SyntaxException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the query error <" + expected + ">");
    }

    private static void expectLookup(String text, String expected) throws Exception {
        try {
            Query.resolve(config(QUERY_SAMPLE), text);
        } catch (Query.LookupException e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected the lookup error <" + expected + ">");
    }

    private static void queryChecks() {
        check("a bare key is a query", () -> Query.check("name"));
        check("a section key query", () -> Query.check("server.port"));
        check("a leading dot query", () -> Query.check(".name"));
        check("an empty query", () -> expectQuerySyntax("",
                "invalid query '': a query must not be empty."));
        check("a trailing dot", () -> expectQuerySyntax("server.",
                "invalid query 'server.': a key name is missing after the last '.'."));
        check("a double dot", () -> expectQuerySyntax("a..b",
                "invalid query 'a..b': a section or key name is missing between two dots."));
        check("a leading double dot", () -> {
            try {
                Query.check("..name");
            } catch (Query.SyntaxException e) {
                return;
            }
            throw new AssertionError("expected an error");
        });
        check("a single dot", () -> {
            try {
                Query.check(".");
            } catch (Query.SyntaxException e) {
                return;
            }
            throw new AssertionError("expected an error");
        });
        check("splitting a bare key", () ->
                assertEquals(List.of("", "name"),
                        List.of(Query.split(config(QUERY_SAMPLE), "name"))));
        check("splitting a section key", () ->
                assertEquals(List.of("server", "port"),
                        List.of(Query.split(config(QUERY_SAMPLE), "server.port"))));
        check("splitting a leading dot", () ->
                assertEquals(List.of("", "name"),
                        List.of(Query.split(config(QUERY_SAMPLE), ".name"))));
        check("the longest section prefix wins", () ->
                assertEquals(List.of("db.local", "host"),
                        List.of(Query.split(config(QUERY_SAMPLE), "db.local.host"))));
        check("a shorter section prefix is used when it is the better match", () ->
                assertEquals(List.of("db", "host"),
                        List.of(Query.split(config(QUERY_SAMPLE), "db.host"))));
        check("an unknown section falls back to the first dot", () ->
                assertEquals(List.of("nope", "key.more"),
                        List.of(Query.split(config(QUERY_SAMPLE), "nope.key.more"))));
        check("a global value", () ->
                assertEquals("demo", Query.resolve(config(QUERY_SAMPLE), "name").text()));
        check("a global value with a leading dot", () ->
                assertEquals("demo", Query.resolve(config(QUERY_SAMPLE), ".name").text()));
        check("a section value", () ->
                assertEquals("8080", Query.resolve(config(QUERY_SAMPLE), "server.port").text()));
        check("a value keeps its type", () -> assertEquals(Value.Kind.INTEGER,
                Query.resolve(config(QUERY_SAMPLE), "server.port").kind()));
        check("a section named with dots", () -> assertEquals("localhost",
                Query.resolve(config(QUERY_SAMPLE), "db.local.host").text()));
        check("a dotted section wins over a short one", () ->
                assertEquals("shadowed", Query.resolve(config(QUERY_SAMPLE), "db.host").text()));
        check("a missing key", () -> expectLookup("server.nope",
                "query 'server.nope': section \"server\" has no key \"nope\"."));
        check("a missing global key", () -> expectLookup("nope",
                "query 'nope': the global section has no key \"nope\"."));
        check("a missing section", () -> expectLookup("nope.key",
                "query 'nope.key': no section named \"nope\"."));
        check("a missing nested section", () -> expectLookup("nope.key.more",
                "query 'nope.key.more': no section named \"nope\"."));
        check("no global keys", () -> {
            try {
                Query.resolve(config("[server]\nport = 1"), ".name");
            } catch (Query.LookupException e) {
                assertEquals("query '.name': there are no global keys.", e.getMessage());
                return;
            }
            throw new AssertionError("expected an error");
        });
        check("an empty configuration", () -> {
            try {
                Query.resolve(config(""), "name");
            } catch (Query.LookupException e) {
                assertEquals("query 'name': there are no global keys.", e.getMessage());
                return;
            }
            throw new AssertionError("expected an error");
        });
    }

    // -- summary ------------------------------------------------------------

    private static final String SUMMARY_SAMPLE = "name = demo\nversion = 1.4\n[server]\n"
            + "host = 0.0.0.0\nport = 8080\ndebug = true\n[db]\nhost = localhost\n";

    private static void summaryChecks() {
        check("one source", () ->
                assertEquals(List.of("config.ini"), Summary.of(config("a = 1")).sources()));
        check("two sources keep their order", () ->
                assertEquals(List.of("config1.ini", "config2.ini"),
                        Summary.of(mergeAll("a = 1", "b = 2")).sources()));
        check("section count excludes the global section", () ->
                assertEquals(2, Summary.of(config(SUMMARY_SAMPLE)).sectionCount()));
        check("key count includes global keys", () ->
                assertEquals(6, Summary.of(config(SUMMARY_SAMPLE)).keyCount()));
        check("global and section key counts", () -> {
            Summary summary = Summary.of(config(SUMMARY_SAMPLE));
            assertEquals(2, summary.globalKeyCount());
            assertEquals(4, summary.sectionKeyCount());
        });
        check("type counts", () -> {
            Summary summary = Summary.of(config(SUMMARY_SAMPLE));
            assertEquals(1, summary.typeCount(Value.Kind.INTEGER.ordinal()));
            assertEquals(1, summary.typeCount(Value.Kind.DECIMAL.ordinal()));
            assertEquals(1, summary.typeCount(Value.Kind.BOOLEAN.ordinal()));
            assertEquals(3, summary.typeCount(Value.Kind.STRING.ordinal()));
        });
        check("overrides are reported", () ->
                assertEquals(1, Summary.of(mergeAll("a = 1", "a = 2")).overrides()));
        check("the section list starts with the global section", () -> {
            List<String> lines = new ArrayList<>();
            for (Summary.SectionCount section : Summary.of(config(SUMMARY_SAMPLE)).sections()) {
                lines.add(section.name() + "|" + section.keys());
            }
            assertEquals(List.of("null|2", "server|3", "db|1"), lines);
        });
        check("a configuration without global keys", () -> {
            List<Summary.SectionCount> sections = Summary.of(config("[s]\na = 1")).sections();
            assertEquals(1, sections.size());
            assertEquals("s", sections.get(0).name());
        });
        check("an empty configuration", () -> {
            Summary summary = Summary.of(config(""));
            assertEquals(0, summary.sectionCount());
            assertEquals(0, summary.keyCount());
            assertEquals(0, summary.sections().size());
            assertTrue(summary.longestKey() == null, "longest key");
            assertTrue(summary.longestValue() == null, "longest value");
        });
        check("the longest key path", () -> {
            Summary summary = Summary.of(config("a = 1\n[server]\nport = 2"));
            assertEquals("server.port", summary.longestKey());
            assertEquals(11, summary.longestKeyLength());
        });
        check("the first key wins a tie", () -> assertEquals("aa.b",
                Summary.of(config("[aa]\nb = 1\n[ab]\na = 2")).longestKey()));
        check("a global key is its own path", () ->
                assertEquals("longname", Summary.of(config("longname = 1\n[s]\na = 2"))
                        .longestKey()));
        check("lengths count code points", () -> {
            Summary summary = Summary.of(config("[설정]\n이름 = 1"));
            assertEquals("설정.이름", summary.longestKey());
            assertEquals(5, summary.longestKeyLength());
        });
        check("an emoji counts once", () -> {
            Summary summary = Summary.of(config("[s]\n😀 = 1"));
            assertEquals("s.😀", summary.longestKey());
            assertEquals(3, summary.longestKeyLength());
        });
        check("the longest value", () -> {
            Summary summary = Summary.of(config("a = short\nb = muchlonger"));
            assertEquals("muchlonger", summary.longestValue());
            assertEquals(10, summary.longestValueLength());
        });
        check("the first value wins a tie", () ->
                assertEquals("abc", Summary.of(config("a = abc\nb = xyz")).longestValue()));
        check("a quoted value is measured decoded", () -> {
            Summary summary = Summary.of(config("a = \"a\\tb\""));
            assertEquals("a\tb", summary.longestValue());
            assertEquals(3, summary.longestValueLength());
        });
        check("an empty value is measured as zero", () -> {
            Summary summary = Summary.of(config("a ="));
            assertEquals("", summary.longestValue());
            assertEquals(0, summary.longestValueLength());
        });
        check("an override changes the longest value", () ->
                assertEquals("x", Summary.of(mergeAll("a = longvalue", "a = x")).longestValue()));
        check("a short preview is not cut", () -> assertEquals("abc", Summary.preview("abc")));
        check("a preview at the limit is not cut", () ->
                assertEquals("x".repeat(Summary.PREVIEW_LIMIT),
                        Summary.preview("x".repeat(Summary.PREVIEW_LIMIT))));
        check("a long preview is cut", () ->
                assertEquals("x".repeat(Summary.PREVIEW_LIMIT) + "…",
                        Summary.preview("x".repeat(Summary.PREVIEW_LIMIT + 1))));
        check("the preview limit is thirty-two", () -> assertEquals(32, Summary.PREVIEW_LIMIT));
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("the exact text report", () -> assertEquals(
                "source           config.ini\n"
                        + "sections         1\n"
                        + "keys             3\n"
                        + "  global         1\n"
                        + "  section        2\n"
                        + "integers         1\n"
                        + "decimals         0\n"
                        + "booleans         1\n"
                        + "strings          1\n"
                        + "overrides        0\n"
                        + "longestKey       12  \"server.debug\"\n"
                        + "longestValue     4  \"demo\"\n"
                        + "section          (global) 1 key\n"
                        + "section          [server] 2 keys\n",
                Report.renderText(Summary.of(config(SAMPLE)))));
        check("one source line per layer", () -> assertTrue(
                Report.renderText(Summary.of(mergeAll(SAMPLE, "[server]\nport = 9090")))
                        .startsWith("source           config1.ini\nsource           config2.ini\n"),
                "source lines"));
        check("overrides are shown", () -> assertTrue(
                Report.renderText(Summary.of(mergeAll(SAMPLE, "[server]\nport = 9090")))
                        .contains("overrides        1\n"), "overrides line"));
        check("an empty configuration has dashes", () -> {
            String text = Report.renderText(Summary.of(config("")));
            assertTrue(text.contains("longestKey       -\n"), "longest key");
            assertTrue(text.contains("longestValue     -\n"), "longest value");
            assertTrue(!text.contains("section          "), "no section line");
        });
        check("singular and plural", () -> {
            String text = Report.renderText(Summary.of(config("[a]\nx = 1\n[b]\ny = 2\nz = 3")));
            assertTrue(text.contains("section          [a] 1 key\n"), "singular");
            assertTrue(text.contains("section          [b] 2 keys\n"), "plural");
        });
        check("korean text is not escaped", () -> assertTrue(
                Report.renderText(Summary.of(config("a = \"안녕\"")))
                        .contains("longestValue     2  \"안녕\""), "korean"));
        check("a quote in a value is escaped", () -> assertTrue(
                Report.renderText(Summary.of(config("a = 'say \"hi\"'")))
                        .contains("longestValue     8  \"say \\\"hi\\\"\""), "escaped"));
        check("the text report ends with one newline", () -> {
            String text = Report.renderText(Summary.of(config(SAMPLE)));
            assertTrue(text.endsWith("keys\n"), "ends with keys");
            assertTrue(!text.endsWith("\n\n"), "no blank last line");
        });
        check("the exact json report", () -> assertEquals(
                "{\n"
                        + "  \"sources\": [\"config.ini\"],\n"
                        + "  \"sectionCount\": 1,\n"
                        + "  \"keyCount\": 3,\n"
                        + "  \"globalKeyCount\": 1,\n"
                        + "  \"sectionKeyCount\": 2,\n"
                        + "  \"typeCounts\": {\"integer\": 1, \"decimal\": 0, \"boolean\": 1, "
                        + "\"string\": 1},\n"
                        + "  \"overrides\": 0,\n"
                        + "  \"longestKey\": {\"path\": \"server.debug\", \"length\": 12},\n"
                        + "  \"longestValue\": {\"text\": \"demo\", \"length\": 4},\n"
                        + "  \"sections\": [\n"
                        + "    {\"name\": null, \"keys\": 1},\n"
                        + "    {\"name\": \"server\", \"keys\": 2}\n"
                        + "  ]\n"
                        + "}\n",
                Report.renderJson(Summary.of(config(SAMPLE)))));
        check("two sources in json", () -> assertTrue(
                Report.renderJson(Summary.of(mergeAll(SAMPLE, SAMPLE)))
                        .contains("\"sources\": [\"config1.ini\", \"config2.ini\"],"),
                "sources"));
        check("an empty configuration in json", () -> {
            String text = Report.renderJson(Summary.of(config("")));
            assertTrue(text.contains("\"longestKey\": null,"), "longest key");
            assertTrue(text.contains("\"longestValue\": null,"), "longest value");
            assertTrue(text.contains("\"sections\": []\n"), "sections");
        });
        check("json keeps the whole value", () -> {
            String value = "x".repeat(40);
            assertTrue(Report.renderJson(Summary.of(config("a = " + value)))
                    .contains("\"longestValue\": {\"text\": \"" + value + "\", \"length\": 40}"),
                    "uncut");
        });
        check("a plain string value", () ->
                assertEquals("hello\n", Report.renderValue(Value.string("hello"), false)));
        check("a string value as json", () ->
                assertEquals("\"hello\"\n", Report.renderValue(Value.string("hello"), true)));
        check("a string with a newline", () -> {
            assertEquals("a\nb\n", Report.renderValue(Value.string("a\nb"), false));
            assertEquals("\"a\\nb\"\n", Report.renderValue(Value.string("a\nb"), true));
        });
        check("an integer value", () -> {
            assertEquals("42\n", Report.renderValue(Value.infer("42"), false));
            assertEquals("42\n", Report.renderValue(Value.infer("42"), true));
        });
        check("a decimal keeps its literal", () ->
                assertEquals("1.500\n", Report.renderValue(Value.infer("1.500"), true)));
        check("a boolean value", () -> {
            assertEquals("false\n", Report.renderValue(Value.infer("false"), false));
            assertEquals("false\n", Report.renderValue(Value.infer("false"), true));
        });
        check("a number like string stays quoted", () ->
                assertEquals("\"42\"\n", Report.renderValue(Value.string("42"), true)));
        check("korean text stays readable in json", () ->
                assertEquals("\"안성호\"\n", Report.renderValue(Value.string("안성호"), true)));
        check("quoting a quote and a backslash", () ->
                assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c")));
        check("quoting control characters", () ->
                assertEquals("\"\\n\\r\\t\\b\\f\"", Report.jsonQuote("\n\r\t\b\f")));
        check("quoting other control characters", () ->
                assertEquals("\"\\u0001\\u001f\"", Report.jsonQuote("\u0001\u001f")));
        check("del is not escaped", () ->
                assertEquals("\"\u007f\"", Report.jsonQuote("\u007f")));
        check("non-ASCII is kept", () ->
                assertEquals("\"안😀\"", Report.jsonQuote("안😀")));
        check("nul is escaped", () ->
                assertEquals("\"\\u0000\"", Report.jsonQuote("\u0000")));
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliChecks() throws IOException {
        check("stdin is the default source", () -> {
            CliResult result = runCli(new String[] {}, SAMPLE);
            assertEquals(0, result.status());
            assertTrue(result.out().contains("source           <stdin>\n"), "source line");
        });
        check("dash means stdin", () -> {
            CliResult result = runCli(new String[] {"-"}, SAMPLE);
            assertEquals(0, result.status());
            assertTrue(result.out().contains("sections         1\n"), "sections");
        });
        check("a bom on stdin is ignored", () -> {
            byte[] data = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            byte[] rest = "name = demo".getBytes(StandardCharsets.UTF_8);
            byte[] all = new byte[data.length + rest.length];
            System.arraycopy(data, 0, all, 0, data.length);
            System.arraycopy(rest, 0, all, data.length, rest.length);
            CliResult result = runCli(new String[] {}, all);
            assertEquals(0, result.status());
            assertTrue(result.out().contains("keys             1\n"), "keys");
        });
        check("invalid utf8 names the byte offset", () -> {
            CliResult result = runCli(new String[] {},
                    new byte[] {'n', 'a', 'm', 'e', ' ', '=', ' ', (byte) 0xFF});
            assertEquals(3, result.status());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 7).\n", result.err());
        });
        check("empty input is a valid empty configuration", () -> {
            CliResult result = runCli(new String[] {}, new byte[0]);
            assertEquals(0, result.status());
            assertTrue(result.out().contains("keys             0\n"), "keys");
        });
        check("help", () -> {
            CliResult result = runCli("--help");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });
        check("short help", () -> assertEquals(Cli.USAGE, runCli("-h").out()));
        check("an unknown option", () -> {
            CliResult result = runCli("--nope");
            assertEquals(2, result.status());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'iniconf --help' for more information.\n", result.err());
        });
        check("two input files", () -> {
            CliResult result = runCli("a.ini", "b.ini");
            assertEquals(2, result.status());
            assertEquals("Error: expected at most one input file, got 2.\n"
                    + "Try 'iniconf --help' for more information.\n", result.err());
        });
        check("get without a value", () -> assertEquals("Error: option '--get' requires a value.\n"
                + "Try 'iniconf --help' for more information.\n", runCli("--get").err()));
        check("override without a value", () ->
                assertEquals("Error: option '--override' requires a value.\n"
                                + "Try 'iniconf --help' for more information.\n",
                        runCli("--override").err()));
        check("stdin cannot be an override", () -> {
            CliResult result = runCli(new String[] {"--override", "-"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: standard input cannot be used as an override file.\n"
                    + "Try 'iniconf --help' for more information.\n", result.err());
        });
        check("a query syntax error comes before the input", () -> {
            CliResult result = runCli(new String[] {"--get", "a..b"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: invalid query 'a..b': a section or key name is missing between "
                    + "two dots.\nTry 'iniconf --help' for more information.\n", result.err());
        });
        check("a missing file", () -> {
            CliResult result = runCli("no-such-file.ini");
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read 'no-such-file.ini': "),
                    result.err());
            assertTrue(result.err().endsWith("\n"), "newline");
        });

        Path file = Files.createTempFile("iniconf-", ".ini");
        Files.write(file, SAMPLE.getBytes(StandardCharsets.UTF_8));
        Path layer = Files.createTempFile("iniconf-", ".ini");
        Files.write(layer, "[server]\nport = 9090\nworkers = 8\n".getBytes(StandardCharsets.UTF_8));
        Path broken = Files.createTempFile("iniconf-", ".ini");
        Files.write(broken, "name = 1\nname = 2\n".getBytes(StandardCharsets.UTF_8));

        check("a file report", () -> {
            CliResult result = runCli(file.toString());
            assertEquals(0, result.status());
            assertTrue(result.out().contains("source           " + file + "\n"), "source line");
            assertTrue(result.out().contains("section          [server] 2 keys\n"), "section");
        });
        check("a json report", () -> {
            CliResult result = runCli("--json", file.toString());
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("{\n"), "json start");
            assertTrue(result.out().contains("\"sources\": [\"" + file + "\"]"), "sources");
        });
        check("an override file changes the value", () -> {
            CliResult result = runCli("--override", layer.toString(), file.toString());
            assertEquals(0, result.status());
            assertTrue(result.out().contains("overrides        1\n"), "overrides");
            assertTrue(result.out().contains("keys             4\n"), "keys");
        });
        check("options may follow the file", () ->
                assertTrue(runCli(file.toString(), "--json").out().startsWith("{\n"), "json"));
        check("a parse error names the file and the position", () -> {
            CliResult result = runCli(broken.toString());
            assertEquals(3, result.status());
            assertEquals("Error: " + broken + ": line 2, column 1: duplicate key \"name\" in the "
                    + "global section.\n", result.err());
        });
        check("a second layer error names the second file", () -> {
            CliResult result = runCli("-o", broken.toString(), file.toString());
            assertEquals(3, result.status());
            assertTrue(result.err().contains(broken + ": line 2, column 1:"), result.err());
        });
        check("an input error wins over a lookup error", () -> {
            CliResult result = runCli(new String[] {"--get", "nope", "no-such-file.ini"}, SAMPLE);
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read 'no-such-file.ini':"),
                    result.err());
        });
        check("a global key", () -> {
            CliResult result = runCli(new String[] {"--get", "name"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("demo\n", result.out());
        });
        check("a section key", () -> {
            CliResult result = runCli(new String[] {"-g", "server.port"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("8080\n", result.out());
        });
        check("the equals form", () -> {
            CliResult result = runCli(new String[] {"--get=server.debug"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("true\n", result.out());
        });
        check("a json string is quoted", () -> {
            CliResult result = runCli(new String[] {"--get", "name", "--json"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("\"demo\"\n", result.out());
        });
        check("a json boolean is bare", () -> {
            CliResult result = runCli(new String[] {"--json", "-g", "server.debug"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("true\n", result.out());
        });
        check("the last query wins", () -> {
            CliResult result = runCli(new String[] {"-g", "name", "-g", "server.port"}, SAMPLE);
            assertEquals(0, result.status());
            assertEquals("8080\n", result.out());
        });
        check("an override changes the selected value", () -> {
            CliResult result = runCli(new String[] {"-o", layer.toString(), "-g", "server.port"},
                    SAMPLE);
            assertEquals(0, result.status());
            assertEquals("9090\n", result.out());
        });
        check("a missing key exits two without the help hint", () -> {
            CliResult result = runCli(new String[] {"-g", "server.nope"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: query 'server.nope': section \"server\" has no key \"nope\".\n",
                    result.err());
        });
        check("a missing section exits two", () -> {
            CliResult result = runCli(new String[] {"-g", "nope.key"}, SAMPLE);
            assertEquals(2, result.status());
            assertEquals("Error: query 'nope.key': no section named \"nope\".\n", result.err());
        });
        check("a value with a newline is printed as it is", () -> {
            CliResult result = runCli(new String[] {"-g", "note"}, "note = \"a\\nb\"\n");
            assertEquals(0, result.status());
            assertEquals("a\nb\n", result.out());
        });

        Files.deleteIfExists(file);
        Files.deleteIfExists(layer);
        Files.deleteIfExists(broken);
    }
}
