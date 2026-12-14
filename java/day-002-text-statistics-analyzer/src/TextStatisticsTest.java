import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

/**
 * Day 2 — tests for the analyser, the reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out TextStatisticsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class TextStatisticsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();

    private TextStatisticsTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    public static void main(String[] args) {
        // --- character classes -------------------------------------------
        check("letters are word characters", () -> {
            for (int codePoint : new int[] {'a', 'Z', '0', '9', '_', '한', 'é'}) {
                assertTrue(TextAnalyzer.isWordChar(codePoint), "expected word char " + codePoint);
            }
        });
        check("punctuation is not a word character", () -> {
            for (int codePoint : new int[] {' ', ',', '.', '-', '\'', '\u2019', '!', 0x1F642}) {
                assertTrue(!TextAnalyzer.isWordChar(codePoint), "unexpected word char " + codePoint);
            }
        });
        check("terminators", () -> {
            assertTrue(TextAnalyzer.isTerminator('.'), "full stop");
            assertTrue(TextAnalyzer.isTerminator('!'), "exclamation mark");
            assertTrue(TextAnalyzer.isTerminator('?'), "question mark");
            assertTrue(!TextAnalyzer.isTerminator(','), "comma is not a terminator");
        });
        check("only ascii whitespace counts as space", () -> {
            for (int codePoint : new int[] {' ', '\t', '\n', '\r', 0x0B, '\f'}) {
                assertTrue(TextAnalyzer.isSpace(codePoint), "expected space " + codePoint);
            }
            assertTrue(!TextAnalyzer.isSpace(0x00A0), "no-break space is not whitespace here");
        });

        // --- tokenizing ---------------------------------------------------
        check("simple sentence", () -> assertEquals(List.of("Hello", "world"), TextAnalyzer.tokenize("Hello world")));
        check("punctuation is dropped", () -> assertEquals(List.of("Hi", "there", "yes", "ok", "done"),
                TextAnalyzer.tokenize("Hi, there! (yes) [ok]; done.")));
        check("apostrophe inside a word is kept", () -> assertEquals(List.of("don't", "stop"),
                TextAnalyzer.tokenize("don't stop")));
        check("typographic apostrophe inside a word is kept", () -> assertEquals(List.of("it’s", "fine"),
                TextAnalyzer.tokenize("it’s fine")));
        check("surrounding quotes are dropped", () -> assertEquals(List.of("quoted", "and", "double"),
                TextAnalyzer.tokenize("'quoted' and \"double\"")));
        check("empty quotes do not start a word", () -> assertEquals(List.of("rock", "n"),
                TextAnalyzer.tokenize("rock''n")));
        check("digits and underscores belong to words", () -> assertEquals(List.of("v2", "_private", "snake_case", "3", "14"),
                TextAnalyzer.tokenize("v2 _private snake_case 3.14")));
        check("unicode words", () -> assertEquals(List.of("안녕하세요", "세계"),
                TextAnalyzer.tokenize("안녕하세요 세계")));
        check("accented words", () -> assertEquals(List.of("café", "naïve"),
                TextAnalyzer.tokenize("café naïve")));
        check("emoji separate words", () -> assertEquals(List.of("good", "day"),
                TextAnalyzer.tokenize("good\uD83D\uDE42day")));
        check("empty text has no words", () -> assertEquals(List.of(), TextAnalyzer.tokenize("")));
        check("punctuation only has no words", () -> assertEquals(List.of(), TextAnalyzer.tokenize(" ... --- ")));
        check("trailing apostrophe is dropped", () -> assertEquals(List.of("words"),
                TextAnalyzer.tokenize("words'")));

        // --- lines --------------------------------------------------------
        check("empty text has no lines", () -> assertEqualsLong(0, TextAnalyzer.countLines("")));
        check("text without final newline", () -> assertEqualsLong(2, TextAnalyzer.countLines("a\nb")));
        check("text with final newline", () -> assertEqualsLong(2, TextAnalyzer.countLines("a\nb\n")));
        check("single newline is one line", () -> assertEqualsLong(1, TextAnalyzer.countLines("\n")));
        check("blank lines count", () -> assertEqualsLong(3, TextAnalyzer.countLines("a\n\nb\n")));
        check("carriage return only is one line", () -> assertEqualsLong(1, TextAnalyzer.countLines("a\rb")));

        // --- sentences ----------------------------------------------------
        check("empty text has no sentences", () -> assertEqualsLong(0, TextAnalyzer.countSentences("")));
        check("text without terminator is one sentence", () -> assertEqualsLong(1, TextAnalyzer.countSentences("just words")));
        check("two sentences", () -> assertEqualsLong(2, TextAnalyzer.countSentences("Hello. Bye!")));
        check("leading ellipsis is not a sentence", () -> assertEqualsLong(1, TextAnalyzer.countSentences("... and then")));
        check("terminator run counts once", () -> assertEqualsLong(2, TextAnalyzer.countSentences("Really?! Yes.")));
        check("decimal point does not split", () -> assertEqualsLong(1, TextAnalyzer.countSentences("Pi is 3.14159 and that is it.")));
        check("no space after full stop does not split", () -> assertEqualsLong(1, TextAnalyzer.countSentences("A.B")));
        check("terminator run at end", () -> assertEqualsLong(1, TextAnalyzer.countSentences("Wait...")));
        check("newline does not end a sentence", () -> assertEqualsLong(1, TextAnalyzer.countSentences("One\nTwo\n")));
        check("korean sentences", () -> assertEqualsLong(2, TextAnalyzer.countSentences("안녕하세요. 반갑습니다!")));
        check("punctuation only is no sentence", () -> assertEqualsLong(0, TextAnalyzer.countSentences("?!.")));

        // --- metrics ------------------------------------------------------
        check("ascii metrics", () -> assertEquals(new TextMetrics(2, 3, 15, 15, 2),
                TextAnalyzer.measure("One two.\nThree\n")));
        check("multibyte text counts characters and bytes differently", () -> {
            TextMetrics metrics = TextAnalyzer.measure("한글\n");
            assertEqualsLong(3, metrics.characters());
            assertEqualsLong(7, metrics.bytes());
        });
        check("astral character is one character", () -> {
            TextMetrics metrics = TextAnalyzer.measure("\uD834\uDD1E");
            assertEqualsLong(1, metrics.characters());
            assertEqualsLong(4, metrics.bytes());
        });
        check("empty metrics", () -> assertEquals(new TextMetrics(0, 0, 0, 0, 0), TextAnalyzer.measure("")));

        // --- frequency ----------------------------------------------------
        check("counts are ranked by frequency", () -> assertEquals(
                List.of(new WordFrequency("a", 3), new WordFrequency("b", 2), new WordFrequency("c", 1)),
                WordFrequency.count(List.of("b", "a", "a", "c", "a", "b"), false)));
        check("ties are ordered by word", () -> assertEquals(
                List.of(new WordFrequency("apple", 2), new WordFrequency("fig", 2), new WordFrequency("pear", 2)),
                WordFrequency.count(List.of("pear", "apple", "fig", "apple", "fig", "pear"), false)));
        check("uppercase sorts before lowercase", () -> assertEquals(
                List.of(new WordFrequency("B", 1), new WordFrequency("a", 1)),
                WordFrequency.count(List.of("a", "B"), false)));
        check("case sensitive by default", () -> assertEquals(
                List.of(new WordFrequency("the", 2), new WordFrequency("The", 1)),
                WordFrequency.count(List.of("The", "the", "the"), false)));
        check("ignore case merges forms", () -> assertEquals(
                List.of(new WordFrequency("the", 3), new WordFrequency("cat", 1)),
                WordFrequency.count(List.of("The", "the", "THE", "cat"), true)));
        check("ignore case keeps korean unchanged", () -> assertEquals(
                List.of(new WordFrequency("안녕", 2)),
                WordFrequency.count(List.of("안녕", "안녕"), true)));
        check("empty token list", () -> assertEquals(List.of(), WordFrequency.count(List.of(), false)));
        check("case fold", () -> assertEquals("mixed", WordFrequency.caseFold("MiXeD")));
        check("code point comparison prefers a shorter prefix", () -> {
            assertTrue(WordFrequency.compareCodePoints("ab", "abc") < 0, "ab < abc");
            assertTrue(WordFrequency.compareCodePoints("abc", "ab") > 0, "abc > ab");
            assertEqualsLong(0, WordFrequency.compareCodePoints("same", "same"));
        });
        check("limit takes the best entries", () -> assertEquals(
                List.of(new WordFrequency("a", 2), new WordFrequency("b", 1)),
                WordFrequency.limit(WordFrequency.count(List.of("a", "a", "b", "c"), false), 2)));
        check("limit larger than available", () -> assertEqualsLong(4,
                WordFrequency.limit(WordFrequency.count(List.of("a", "a", "b", "c", "d"), false), 99).size()));

        // --- text report ---------------------------------------------------
        check("text report rows", () -> assertEquals(
                "lines       1\n"
                        + "words       6\n"
                        + "characters  29\n"
                        + "bytes       29\n"
                        + "sentences   1\n",
                firstFiveLines(Report.renderText(sample()))));
        check("text report header and words", () -> {
            List<String> lines = Report.renderText(sample()).lines().toList();
            assertEquals("top 3 words of 3 distinct (case-sensitive):", lines.get(5));
            assertEquals("  1. three                   3", lines.get(6));
            assertEquals("  2. two                     2", lines.get(7));
            assertEquals("  3. one                     1", lines.get(8));
        });
        check("ignore case header", () -> assertTrue(
                Report.renderText(Analysis.of("sample.txt", SAMPLE, 3, true))
                        .contains("(case-insensitive)"), "case-insensitive header"));
        check("limit shows fewer words than exist", () -> assertTrue(
                Report.renderText(Analysis.of("sample.txt", SAMPLE, 1, false))
                        .contains("top 1 words of 3 distinct"), "limited header"));
        check("long word widens the column", () -> {
            String longWord = "antidisestablishmentarianism";
            List<String> lines = Report.renderText(
                    Analysis.of("x", longWord + " " + longWord + " x", 3, false)).lines().toList();
            assertTrue(lines.get(6).startsWith("  1. " + longWord), "first row word");
            assertTrue(lines.get(7).startsWith("  2. x"), "second row word");
            assertEqualsLong(lines.get(6).length(), lines.get(7).length());
        });
        check("empty input has no word rows", () -> {
            List<String> lines = Report.renderText(Analysis.of("x", "", 10, false)).lines().toList();
            assertEqualsLong(6, lines.size());
            assertEquals("top 0 words of 0 distinct (case-sensitive):", lines.get(5));
        });
        check("every text report ends with one newline", () -> {
            String report = Report.renderText(sample());
            assertTrue(report.endsWith("\n") && !report.endsWith("\n\n"), "single trailing newline");
        });

        // --- json report ---------------------------------------------------
        check("json layout", () -> assertEquals(
                "{\n"
                        + "  \"input\": \"sample.txt\",\n"
                        + "  \"lines\": 1,\n"
                        + "  \"words\": 6,\n"
                        + "  \"characters\": 29,\n"
                        + "  \"bytes\": 29,\n"
                        + "  \"sentences\": 1,\n"
                        + "  \"distinctWords\": 3,\n"
                        + "  \"top\": 1,\n"
                        + "  \"ignoreCase\": false,\n"
                        + "  \"wordFrequencies\": [\n"
                        + "    {\"word\": \"three\", \"count\": 3}\n"
                        + "  ]\n"
                        + "}\n",
                Report.renderJson(Analysis.of("sample.txt", SAMPLE, 1, false))));
        check("json empty word list", () -> {
            String json = Report.renderJson(Analysis.of("x", "", 10, false));
            assertTrue(json.contains("\"wordFrequencies\": []"), "empty array");
            assertTrue(json.endsWith("}\n"), "trailing brace");
        });
        check("json reports the ignore-case flag", () -> assertTrue(
                Report.renderJson(Analysis.of("x", SAMPLE, 3, true)).contains("\"ignoreCase\": true"),
                "ignoreCase true"));
        check("json reports the stdin name", () -> assertTrue(
                Report.renderJson(Analysis.of(SourceReader.STDIN_NAME, SAMPLE, 3, false)).contains("\"input\": \"<stdin>\""),
                "stdin name"));
        check("json escapes quotes and backslashes", () -> assertEquals("\"a\\\"b\\\\c\"", Report.jsonString("a\"b\\c")));
        check("json escapes control characters", () -> {
            assertEquals("\"a\\nb\\tc\"", Report.jsonString("a\nb\tc"));
            assertEquals("\"\\u0001\"", Report.jsonString("\u0001"));
        });
        check("json keeps non-ascii readable", () -> assertEquals("\"한글\"", Report.jsonString("한글")));

        // --- decoding ------------------------------------------------------
        check("valid utf-8 decodes", () -> assertEquals("한글\n", SourceReader.decode("한글\n".getBytes(StandardCharsets.UTF_8), "x")));
        check("empty input decodes", () -> assertEquals("", SourceReader.decode(new byte[0], "x")));
        check("invalid utf-8 is rejected with an offset", () -> {
            byte[] bytes = {'o', 'k', ' ', (byte) 0xFF, '\n'};
            try {
                SourceReader.decode(bytes, "bad.txt");
            } catch (SourceReader.InputException e) {
                assertEquals("'bad.txt' is not valid UTF-8 (byte offset 3).", e.getMessage());
                return;
            }
            throw new AssertionError("expected an InputException");
        });
        check("truncated utf-8 sequence is rejected", () -> {
            byte[] bytes = {'a', (byte) 0xED, (byte) 0xA0, (byte) 0x80}; // encoded surrogate
            try {
                SourceReader.decode(bytes, "bad.txt");
            } catch (SourceReader.InputException e) {
                assertTrue(e.getMessage().contains("not valid UTF-8"), "invalid sequence");
                return;
            }
            throw new AssertionError("expected an InputException");
        });

        // --- command line --------------------------------------------------
        check("defaults read standard input", () -> assertEquals(
                new Cli.Options("-", 10, false, false, false), Cli.parse(new String[0])));
        check("file is taken positionally", () -> assertEquals("notes.txt", Cli.parse(new String[] {"notes.txt"}).source()));
        check("dash means standard input", () -> assertEquals("-", Cli.parse(new String[] {"-"}).source()));
        check("top short and long", () -> {
            assertEqualsLong(3, Cli.parse(new String[] {"-n", "3"}).top());
            assertEqualsLong(4, Cli.parse(new String[] {"--top", "4"}).top());
        });
        check("top with equals sign", () -> assertEqualsLong(7, Cli.parse(new String[] {"--top=7"}).top()));
        check("top too large means everything", () -> assertEqualsLong(Integer.MAX_VALUE,
                Cli.parse(new String[] {"--top", "999999999999999999999"}).top()));
        check("ignore case flags", () -> {
            assertTrue(Cli.parse(new String[] {"-i"}).ignoreCase(), "-i");
            assertTrue(Cli.parse(new String[] {"--ignore-case"}).ignoreCase(), "--ignore-case");
        });
        check("json flag", () -> assertTrue(Cli.parse(new String[] {"--json"}).asJson(), "--json"));
        check("help flags", () -> {
            assertTrue(Cli.parse(new String[] {"-h"}).wantHelp(), "-h");
            assertTrue(Cli.parse(new String[] {"--help"}).wantHelp(), "--help");
        });
        check("options after the file", () -> {
            Cli.Options options = Cli.parse(new String[] {"notes.txt", "--top", "2", "-i"});
            assertEquals("notes.txt", options.source());
            assertEqualsLong(2, options.top());
            assertTrue(options.ignoreCase(), "ignore case");
        });
        check("double dash stops option parsing", () -> assertEquals("--weird-name.txt",
                Cli.parse(new String[] {"--", "--weird-name.txt"}).source()));
        check("unknown option is rejected", () -> assertUsage(new String[] {"--nope"}, "unknown option"));
        check("top needs a value", () -> assertUsage(new String[] {"--top"}, "requires a value"));
        check("top must be a number", () -> assertUsage(new String[] {"--top", "many"}, "not a positive whole number"));
        check("top must be positive", () -> assertUsage(new String[] {"--top", "0"}, "at least 1"));
        check("top rejects a fraction", () -> assertUsage(new String[] {"--top", "2.5"}, "not a positive whole number"));
        check("only one file", () -> assertUsage(new String[] {"a.txt", "b.txt"}, "at most one input file"));

        // --- running -------------------------------------------------------
        check("reports a file", () -> {
            Path file = tempFile("one two two.\nThree three three.\n");
            CliResult result = cli("--top", "2", file.toString());
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertEquals("", result.err());
            assertTrue(result.out().contains("lines       2"), "lines");
            assertTrue(result.out().contains("sentences   2"), "sentences");
            assertTrue(result.out().contains("top 2 words of 4 distinct (case-sensitive):"), "header");
        });
        check("reads standard input", () -> {
            CliResult result = cliWithStdin("Hello hello.\n", new String[0]);
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertTrue(result.out().contains("words       2"), "words");
        });
        check("dash reads standard input", () -> {
            CliResult result = cliWithStdin("a b c", new String[] {"-"});
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertTrue(result.out().contains("words       3"), "words");
        });
        check("json output", () -> {
            Path file = tempFile("a a b");
            CliResult result = cli("--json", file.toString());
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertTrue(result.out().startsWith("{\n"), "json object");
            assertTrue(result.out().contains("\"input\": \"" + file + "\""), "input name");
        });
        check("korean input counts characters and bytes", () -> {
            Path file = tempFile("안녕하세요\n");
            CliResult result = cli(file.toString());
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertTrue(result.out().contains("characters  6"), "characters");
            assertTrue(result.out().contains("bytes       16"), "bytes");
        });
        check("missing file is an input error", () -> {
            CliResult result = cli("definitely-absent-file.txt");
            assertEqualsLong(Cli.EXIT_INPUT, result.code());
            assertEquals("", result.out());
            assertTrue(result.err().contains("cannot read"), "cannot read");
            assertTrue(result.err().contains("No such file or directory"), "reason");
        });
        check("invalid utf-8 is reported with an offset", () -> {
            Path file = tempBytes("ok \u0000\n".getBytes(StandardCharsets.UTF_8), 3, (byte) 0xFF);
            CliResult result = cli(file.toString());
            assertEqualsLong(Cli.EXIT_INPUT, result.code());
            assertTrue(result.err().contains("is not valid UTF-8 (byte offset 3)"), result.err());
        });
        check("usage error exit status", () -> {
            CliResult result = cli("--top", "zero");
            assertEqualsLong(Cli.EXIT_USAGE, result.code());
            assertEquals("", result.out());
            assertTrue(result.err().contains("Error:"), "error prefix");
            assertTrue(result.err().contains("Try 'textstats --help' for more information."), "hint");
        });
        check("help prints usage and succeeds", () -> {
            CliResult result = cli("--help");
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertEquals("", result.err());
            assertTrue(result.out().startsWith("Usage: textstats"), "usage");
            assertTrue(result.out().contains("--ignore-case"), "option list");
        });
        check("help wins over a bad file", () -> {
            CliResult result = cli("--help", "missing.txt");
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertTrue(result.out().contains("Usage: textstats"), "usage");
        });
        check("empty file", () -> {
            Path file = tempFile("");
            CliResult result = cli(file.toString());
            assertEqualsLong(Cli.EXIT_OK, result.code());
            assertTrue(result.out().contains("top 0 words of 0 distinct"), "empty report");
        });

        report();
    }

    /* ------------------------------------------------------------------ */
    /* Fixtures                                                           */
    /* ------------------------------------------------------------------ */

    private static final String SAMPLE = "one two two three three three";

    private static Analysis sample() {
        return Analysis.of("sample.txt", SAMPLE, 3, false);
    }

    private static String firstFiveLines(String report) {
        String[] lines = report.split("\n", 6);
        StringBuilder head = new StringBuilder();
        for (int index = 0; index < 5; index++) {
            head.append(lines[index]).append('\n');
        }
        return head.toString();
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

    private static void assertEqualsLong(long expected, long actual) {
        if (expected != actual) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertTrue(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void assertUsage(String[] args, String expectedMessagePart) {
        try {
            Cli.parse(args);
        } catch (Cli.UsageException e) {
            assertTrue(e.getMessage().contains(expectedMessagePart),
                    "message <" + e.getMessage() + "> does not contain <" + expectedMessagePart + ">");
            return;
        }
        throw new AssertionError("expected a usage error containing <" + expectedMessagePart + ">");
    }

    private static void report() {
        int total = passed + failures.size();
        for (String failure : failures) {
            System.err.println("FAIL: " + failure);
        }
        if (failures.isEmpty()) {
            System.out.println("OK — " + passed + "/" + total + " checks passed");
            System.exit(0);
        }
        System.out.println("FAILED — " + failures.size() + "/" + total + " checks failed");
        System.exit(1);
    }

    /* ------------------------------------------------------------------ */
    /* CLI helpers                                                        */
    /* ------------------------------------------------------------------ */

    private record CliResult(int code, String out, String err) {
    }

    private static CliResult cli(String... args) {
        return cliWithStdin("", args);
    }

    private static CliResult cliWithStdin(String stdin, String... args) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        InputStream in = new java.io.ByteArrayInputStream(stdin.getBytes(StandardCharsets.UTF_8));
        int code = Cli.run(args, out, err, in);
        out.flush();
        err.flush();
        return new CliResult(code, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static Path tempFile(String content) throws IOException {
        Path file = Files.createTempFile("textstats", ".txt");
        Files.writeString(file, content, StandardCharsets.UTF_8);
        file.toFile().deleteOnExit();
        return file;
    }

    private static Path tempBytes(byte[] content, int replaceAt, byte replacement) throws IOException {
        byte[] copy = content.clone();
        copy[replaceAt] = replacement;
        Path file = Files.createTempFile("textstats", ".txt");
        Files.write(file, copy);
        file.toFile().deleteOnExit();
        return file;
    }
}
