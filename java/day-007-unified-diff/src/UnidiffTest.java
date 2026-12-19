import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;

/**
 * Day 7 — tests for strict UTF-8 decoding, line splitting, the LCS script,
 * hunk grouping, renderers and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out UnidiffTest}; the process exits with status 1 if
 * anything fails.
 */
public final class UnidiffTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private UnidiffTest() {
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
        tempDir = Files.createTempDirectory("unidiff-test-");
        decodeChecks();
        splitChecks();
        readChecks();
        lcsLengthChecks();
        scriptChecks();
        summaryChecks();
        hunkHeaderChecks();
        groupingChecks();
        renderChecks();
        cliUsageChecks();
        cliDiffChecks();
        cliStdinChecks();
        cliInputErrorChecks();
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

    private static List<Line> lines(String text) {
        return SourceReader.splitLines(text);
    }

    private static List<Line> withNewline(List<String> texts) {
        List<Line> result = new ArrayList<>();
        for (String text : texts) {
            result.add(new Line(text, true));
        }
        return result;
    }

    private static String kinds(List<Op> ops) {
        StringBuilder out = new StringBuilder();
        for (Op op : ops) {
            out.append(op.kind());
        }
        return out.toString();
    }

    private static List<Line> apply(List<Op> ops, List<Line> old) {
        List<Line> result = new ArrayList<>();
        int position = 0;
        for (Op op : ops) {
            if (op.kind() == Op.EQUAL) {
                if (!old.get(position).equals(op.line())) {
                    throw new AssertionError("equal op does not match the old line");
                }
                result.add(op.line());
                position++;
            } else if (op.kind() == Op.DELETE) {
                if (!old.get(position).equals(op.line())) {
                    throw new AssertionError("delete op does not match the old line");
                }
                position++;
            } else {
                result.add(op.line());
            }
        }
        if (position != old.size()) {
            throw new AssertionError("script did not consume the whole old file");
        }
        return result;
    }

    private static List<Op> script(String oldText, String newText) throws Exception {
        return LcsDiff.buildScript(lines(oldText), lines(newText));
    }

    private static TextFile file(String name, String text) {
        return new TextFile(name, lines(text));
    }

    private static DiffSummary summarize(String oldText, String newText, int context)
            throws Exception {
        TextFile old = file("old.txt", oldText);
        TextFile newFile = file("new.txt", newText);
        List<Op> ops = LcsDiff.buildScript(old.lines(), newFile.lines());
        return DiffAnalyzer.buildSummary(old, newFile, ops, context);
    }

    private static DiffSummary summarize(String oldText, String newText) throws Exception {
        return summarize(oldText, newText, 3);
    }

    private static List<String> headers(DiffSummary summary) {
        List<String> result = new ArrayList<>();
        for (Hunk hunk : summary.hunks()) {
            result.add(hunk.header());
        }
        return result;
    }

    private static String writeText(String name, String text) throws IOException {
        Path path = tempDir.resolve(name);
        if (path.getParent() != null) {
            Files.createDirectories(path.getParent());
        }
        Files.writeString(path, text, StandardCharsets.UTF_8);
        return path.toString();
    }

    private static String writeBytes(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path.toString();
    }

    private static CliResult runCli(String... args) {
        return runCli(new byte[0], args);
    }

    private static CliResult runCli(byte[] stdinBytes, String... args) {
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

    // -- strict UTF-8 decoding ----------------------------------------------

    private static void decodeChecks() {
        check("decode ascii", () -> assertEquals("hello\n",
                SourceReader.decode("hello\n".getBytes(StandardCharsets.UTF_8), "a")));
        check("decode korean and emoji", () -> assertEquals("안녕하세요 🌟",
                SourceReader.decode("안녕하세요 🌟".getBytes(StandardCharsets.UTF_8), "a")));
        check("decode empty", () -> assertEquals("",
                SourceReader.decode(new byte[0], "a")));
        check("one leading bom is dropped", () -> assertEquals("Day\n",
                SourceReader.decode(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                        'D', 'a', 'y', '\n'}, "a")));
        check("second bom is kept", () -> assertEquals("\uFEFFDay\n",
                SourceReader.decode(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                        (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'D', 'a', 'y', '\n'}, "a")));
        check("bom in the middle is kept", () -> assertEquals("a\uFEFFb",
                SourceReader.decode(new byte[] {'a', (byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                        'b'}, "a")));

        check("invalid byte at start", () -> {
            try {
                SourceReader.decode(new byte[] {(byte) 0xFF, '\n'}, "in.txt");
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertEquals("'in.txt' is not valid UTF-8 (byte offset 0).", e.getMessage());
            }
        });
        check("invalid byte offset counts bytes", () -> {
            byte[] prefix = "한 ".getBytes(StandardCharsets.UTF_8);
            byte[] data = Arrays.copyOf(prefix, prefix.length + 1);
            data[prefix.length] = (byte) 0xFF;
            try {
                SourceReader.decode(data, "한글.txt");
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertEquals("'한글.txt' is not valid UTF-8 (byte offset 4).", e.getMessage());
            }
        });
        check("truncated sequence", () -> {
            try {
                SourceReader.decode(new byte[] {'a', 'b', (byte) 0xE2, (byte) 0x82}, "x");
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertTrue(e.getMessage().contains("byte offset 2"), e.getMessage());
            }
        });
        check("overlong encoding", () -> {
            try {
                SourceReader.decode(new byte[] {(byte) 0xC0, (byte) 0xAF}, "x");
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertTrue(e.getMessage().contains("byte offset 0"), e.getMessage());
            }
        });
        check("surrogate encoding", () -> {
            try {
                SourceReader.decode(new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80}, "x");
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertTrue(e.getMessage().contains("byte offset 0"), e.getMessage());
            }
        });
        check("continuation without lead", () -> {
            try {
                SourceReader.decode(new byte[] {(byte) 0x80}, "x");
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertTrue(e.getMessage().contains("byte offset 0"), e.getMessage());
            }
        });
    }

    // -- line splitting -----------------------------------------------------

    private static void splitChecks() {
        check("split empty text", () -> assertEquals(List.of(), lines("")));
        check("split single line without newline", () -> assertEquals(List.of(new Line("abc", false)), lines("abc")));
        check("split single line with lf", () -> assertEquals(List.of(new Line("abc", true)), lines("abc\n")));
        check("split two lines with lf", () -> assertEquals(
                List.of(new Line("a", true), new Line("b", true)), lines("a\nb\n")));
        check("split last line without newline", () -> assertEquals(
                List.of(new Line("a", true), new Line("b", false)), lines("a\nb")));
        check("split crlf is one terminator", () -> assertEquals(
                List.of(new Line("a", true), new Line("b", true)), lines("a\r\nb\r\n")));
        check("split bare cr is a terminator", () -> assertEquals(
                List.of(new Line("a", true), new Line("b", true)), lines("a\rb\r")));
        check("split mixed terminators", () -> assertEquals(
                List.of(new Line("a", true), new Line("b", true), new Line("c", true),
                        new Line("d", false)),
                lines("a\r\nb\rc\nd")));
        check("only a newline is one empty line", () -> assertEquals(
                List.of(new Line("", true)), lines("\n")));
        check("only a crlf is one empty line", () -> assertEquals(
                List.of(new Line("", true)), lines("\r\n")));
        check("two newlines are two empty lines", () -> assertEquals(
                List.of(new Line("", true), new Line("", true)), lines("\n\n")));
        check("blank line between text", () -> assertEquals(
                List.of(new Line("a", true), new Line("", true), new Line("b", true)),
                lines("a\n\nb\n")));
        check("crlf then bare cr", () -> assertEquals(
                List.of(new Line("a", true), new Line("", true), new Line("b", false)),
                lines("a\r\n\rb")));
        check("unicode text split", () -> assertEquals(
                List.of(new Line("한글", true), new Line("🌟", true)), lines("한글\n🌟\n")));
        check("empty first line", () -> assertEquals(
                List.of(new Line("", true), new Line("a", false)), lines("\na")));
        check("cr at end without lf", () -> assertEquals(
                List.of(new Line("a", true)), lines("a\r")));
    }

    // -- reading files ------------------------------------------------------

    private static void readChecks() {
        check("read file with bom and crlf", () -> {
            String path = writeBytes("read-sample.txt",
                    new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a', '\r', '\n', 'b'});
            TextFile textFile = SourceReader.read(path, new ByteArrayInputStream(new byte[0]));
            assertEquals(path, textFile.name());
            assertEquals(List.of(new Line("a", true), new Line("b", false)), textFile.lines());
        });
        check("stdin is named", () -> {
            TextFile textFile = SourceReader.read("-",
                    new ByteArrayInputStream("one\ntwo\n".getBytes(StandardCharsets.UTF_8)));
            assertEquals("<stdin>", textFile.name());
            assertEquals(List.of(new Line("one", true), new Line("two", true)), textFile.lines());
        });
        check("stdin invalid utf8 names stdin", () -> {
            try {
                SourceReader.read("-", new ByteArrayInputStream(new byte[] {'a', '\n', (byte) 0xFF}));
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertEquals("'<stdin>' is not valid UTF-8 (byte offset 2).", e.getMessage());
            }
        });
        check("missing file message", () -> {
            try {
                SourceReader.read(tempDir.resolve("missing.txt").toString(),
                        new ByteArrayInputStream(new byte[0]));
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertTrue(e.getMessage().startsWith("cannot read '"), e.getMessage());
                assertTrue(e.getMessage().contains("No such file or directory"), e.getMessage());
            }
        });
        check("empty file has no lines", () -> {
            String path = writeBytes("empty.txt", new byte[0]);
            TextFile textFile = SourceReader.read(path, new ByteArrayInputStream(new byte[0]));
            assertEquals(List.of(), textFile.lines());
        });
        check("korean file name kept as given", () -> {
            String path = writeText("이전.txt", "가\n");
            TextFile textFile = SourceReader.read(path, new ByteArrayInputStream(new byte[0]));
            assertEquals(path, textFile.name());
            assertEquals(List.of(new Line("가", true)), textFile.lines());
        });
    }

    // -- LCS length ---------------------------------------------------------

    private static void lcsLengthChecks() {
        check("lcs empty old", () -> assertEquals(0, LcsDiff.lcsLength(List.of(), lines("a\n"))));
        check("lcs empty new", () -> assertEquals(0, LcsDiff.lcsLength(lines("a\n"), List.of())));
        check("lcs both empty", () -> assertEquals(0, LcsDiff.lcsLength(List.of(), List.of())));
        check("lcs identical", () -> assertEquals(3,
                LcsDiff.lcsLength(lines("a\nb\nc\n"), lines("a\nb\nc\n"))));
        check("lcs one common line", () -> assertEquals(1,
                LcsDiff.lcsLength(lines("a\nb\nc\n"), lines("x\nb\ny\n"))));
        check("lcs disjoint", () -> assertEquals(0,
                LcsDiff.lcsLength(lines("a\nb\n"), lines("x\ny\n"))));
        check("lcs repeated lines", () -> assertEquals(3,
                LcsDiff.lcsLength(lines("a\nb\na\nb\n"), lines("b\na\nb\na\n"))));
        check("lcs newline flag matters", () -> assertEquals(1,
                LcsDiff.lcsLength(List.of(new Line("a", true), new Line("b", false)),
                        List.of(new Line("a", true), new Line("b", true)))));
        check("lcs length table limit", () -> {
            List<Line> old = new ArrayList<>();
            List<Line> newLines = new ArrayList<>();
            for (int i = 0; i < 4001; i++) {
                old.add(new Line("o" + i, true));
            }
            for (int i = 0; i < 4000; i++) {
                newLines.add(new Line("n" + i, true));
            }
            try {
                LcsDiff.lcsLength(old, newLines);
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertTrue(e.getMessage().contains("LCS table"), e.getMessage());
                assertTrue(e.getMessage().contains(Long.toString(LcsDiff.MAX_DP_CELLS)),
                        e.getMessage());
            }
        });
    }

    // -- edit script --------------------------------------------------------

    private static void scriptChecks() {
        check("script both empty", () -> assertEquals(List.of(), script("", "")));
        check("script identical files", () -> {
            List<Op> ops = script("a\nb\nc\n", "a\nb\nc\n");
            assertEquals("   ", kinds(ops));
            assertEquals(lines("a\nb\nc\n"), apply(ops, lines("a\nb\nc\n")));
        });
        check("script old empty all inserts", () -> {
            List<Op> ops = script("", "a\nb\n");
            assertEquals("++", kinds(ops));
            assertEquals(List.of(new Line("a", true), new Line("b", true)),
                    List.of(ops.get(0).line(), ops.get(1).line()));
        });
        check("script new empty all deletes", () -> {
            List<Op> ops = script("a\nb\n", "");
            assertEquals("--", kinds(ops));
            assertEquals("a", ops.get(0).line().text());
            assertEquals("b", ops.get(1).line().text());
        });
        check("script replaced line is delete then insert", () -> {
            List<Op> ops = script("a\nb\nc\n", "a\nX\nc\n");
            assertEquals(" -+ ", kinds(ops));
            assertEquals(List.of("a", "b", "X", "c"),
                    List.of(ops.get(0).line().text(), ops.get(1).line().text(),
                            ops.get(2).line().text(), ops.get(3).line().text()));
        });
        check("script insertion in the middle", () -> assertEquals(" + ",
                kinds(script("a\nb\n", "a\nx\nb\n"))));
        check("script deletion in the middle", () -> assertEquals(" - ",
                kinds(script("a\nx\nb\n", "a\nb\n"))));
        check("script insertion at the start", () -> assertEquals("+ ",
                kinds(script("a\n", "x\na\n"))));
        check("script insertion at the end", () -> assertEquals(" +",
                kinds(script("a\n", "a\nx\n"))));
        check("script tie prefers deletion", () -> {
            List<Op> ops = script("a\nb\n", "b\na\n");
            assertEquals("- +", kinds(ops));
            assertEquals(List.of("a", "b", "a"),
                    List.of(ops.get(0).line().text(), ops.get(1).line().text(),
                            ops.get(2).line().text()));
        });
        check("script repeated lines stay short", () -> {
            List<Line> old = lines("a\na\na\nb\n");
            List<Line> newLines = lines("a\na\nb\n");
            List<Op> ops = LcsDiff.buildScript(old, newLines);
            assertEquals("  - ", kinds(ops));
            assertEquals(newLines, apply(ops, old));
        });
        check("script newline flag difference", () -> {
            List<Op> ops = script("a\nb\n", "a\nb");
            assertEquals(" -+", kinds(ops));
            assertTrue(ops.get(1).line().newline(), "removed line should have a newline");
            assertTrue(!ops.get(2).line().newline(), "added line should not have a newline");
        });
        check("script crlf and lf are equal", () -> assertEquals("  ",
                kinds(script("a\r\nb\r\n", "a\nb\n"))));
        check("script crlf changed line", () -> assertEquals(" -+",
                kinds(script("a\r\nb\r\n", "a\r\nc\r\n"))));
        check("script prefix and suffix matched", () -> assertEquals("  -+  ",
                kinds(script("p\np\na\ns\ns\n", "p\np\nx\ns\ns\n"))));
        check("script prefix and suffix do not overlap", () -> assertEquals("  -",
                kinds(script("a\na\na\n", "a\na\n"))));
        check("script suffix without prefix", () -> assertEquals("-+  ",
                kinds(script("x\na\nb\n", "y\na\nb\n"))));
        check("script prefix without suffix", () -> assertEquals("  -+",
                kinds(script("a\nb\nx\n", "a\nb\ny\n"))));
        check("script completely different files", () -> {
            List<Op> ops = script("a\nb\nc\n", "x\ny\nz\n");
            assertEquals("---+++", kinds(ops));
            assertEquals(lines("x\ny\nz\n"), apply(ops, lines("a\nb\nc\n")));
        });
        check("script interleaved changes minimal", () -> {
            List<Op> ops = script("1\n2\n3\n4\n5\n6\n7\n8\n", "1\nX\n3\n4\n5\n6\n7\nY\n");
            assertEquals(2L, kinds(ops).chars().filter(c -> c == '-').count());
            assertEquals(2L, kinds(ops).chars().filter(c -> c == '+').count());
            assertEquals(lines("1\nX\n3\n4\n5\n6\n7\nY\n"), apply(ops, lines("1\n2\n3\n4\n5\n6\n7\n8\n")));
        });
        check("script replays to new file", () -> {
            String oldText = "alpha\nbeta\ngamma\ndelta\nepsilon\n";
            String newText = "alpha\nbeta changed\ngamma\ndelta inserted\nepsilon\nzeta\n";
            List<Op> ops = script(oldText, newText);
            assertEquals(lines(newText), apply(ops, lines(oldText)));
        });
        check("script many lines with a few edits", () -> {
            StringBuilder oldBuilder = new StringBuilder();
            for (int i = 0; i < 300; i++) {
                oldBuilder.append("line ").append(i).append('\n');
            }
            String oldText = oldBuilder.toString();
            List<String> changed = new ArrayList<>();
            for (int i = 0; i < 300; i++) {
                changed.add("line " + i);
            }
            changed.set(10, "changed 10");
            changed.add(150, "inserted");
            changed.set(200, "changed 200");
            List<Line> newLines = withNewline(changed);
            List<Op> ops = LcsDiff.buildScript(lines(oldText), newLines);
            assertEquals(newLines, apply(ops, lines(oldText)));
            assertEquals(2L, kinds(ops).chars().filter(c -> c == '-').count());
            assertEquals(3L, kinds(ops).chars().filter(c -> c == '+').count());
        });
        check("script too large middle reports input error", () -> {
            List<Line> old = new ArrayList<>();
            List<Line> newLines = new ArrayList<>();
            for (int i = 0; i < 4001; i++) {
                old.add(new Line("old-" + i, true));
            }
            for (int i = 0; i < 4000; i++) {
                newLines.add(new Line("new-" + i, true));
            }
            try {
                LcsDiff.buildScript(old, newLines);
                throw new AssertionError("expected an error");
            } catch (InputException e) {
                assertEquals("comparison needs an LCS table of 16012002 cells (limit 16000000).",
                        e.getMessage());
            }
        });
        check("script prefix and suffix shrink the table", () -> {
            List<Line> common = new ArrayList<>();
            for (int i = 0; i < 5000; i++) {
                common.add(new Line("same-" + i, true));
            }
            List<Line> old = new ArrayList<>(common);
            old.add(new Line("old", true));
            old.addAll(common);
            List<Line> newLines = new ArrayList<>(common);
            newLines.add(new Line("new", true));
            newLines.addAll(common);
            List<Op> ops = LcsDiff.buildScript(old, newLines);
            assertEquals(1L, kinds(ops).chars().filter(c -> c == '-').count());
            assertEquals(1L, kinds(ops).chars().filter(c -> c == '+').count());
        });
    }

    // -- summary counts -----------------------------------------------------

    private static void summaryChecks() {
        check("summary identical files", () -> {
            DiffSummary s = summarize("a\nb\n", "a\nb\n");
            assertTrue(s.identical(), "should be identical");
            assertEquals(0, s.added());
            assertEquals(0, s.removed());
            assertEquals(2, s.unchanged());
            assertEquals(2, s.oldLines());
            assertEquals(2, s.newLines());
            assertEquals(List.of(), s.hunks());
        });
        check("summary both empty", () -> {
            DiffSummary s = summarize("", "");
            assertTrue(s.identical(), "should be identical");
            assertEquals(0, s.added());
            assertEquals(0, s.removed());
            assertEquals(0, s.unchanged());
        });
        check("summary replacement counts", () -> {
            DiffSummary s = summarize("a\nb\nc\n", "a\nX\nc\n");
            assertTrue(!s.identical(), "should differ");
            assertEquals(1, s.added());
            assertEquals(1, s.removed());
            assertEquals(2, s.unchanged());
            assertEquals(3, s.oldLines());
            assertEquals(3, s.newLines());
        });
        check("summary names and context copied", () -> {
            DiffSummary s = summarize("a\n", "b\n", 5);
            assertEquals("old.txt", s.oldName());
            assertEquals("new.txt", s.newName());
            assertEquals(5, s.context());
            assertEquals(1, s.hunks().get(0).oldCount());
        });
        check("summary unequal file lengths", () -> {
            DiffSummary s = summarize("a\nb\nc\n", "a\nb\nc\nd\ne\n");
            assertEquals(3, s.oldLines());
            assertEquals(5, s.newLines());
            assertEquals(2, s.added());
            assertEquals(0, s.removed());
            assertEquals(3, s.unchanged());
        });
        check("summary totals are sum of all ops", () -> {
            DiffSummary s = summarize("1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n",
                    "1\nX\n3\n4\n5\n6\n7\n8\nY\n10\n", 1);
            assertEquals(2, s.added());
            assertEquals(2, s.removed());
            assertEquals(8, s.unchanged());
            assertEquals(2, s.hunks().size());
            for (Hunk hunk : s.hunks()) {
                assertTrue(hunk.added() + hunk.removed() > 0, "hunk has a change");
            }
        });
    }

    // -- hunk headers -------------------------------------------------------

    private static void hunkHeaderChecks() {
        check("header single replacement", () -> {
            DiffSummary s = summarize("a\nb\nc\n", "a\nX\nc\n");
            assertEquals(List.of("@@ -1,3 +1,3 @@"), headers(s));
            assertEquals(1, s.hunks().get(0).added());
            assertEquals(1, s.hunks().get(0).removed());
        });
        check("header count printed when one", () -> assertEquals(
                List.of("@@ -1,1 +1,1 @@"), headers(summarize("a\n", "b\n"))));
        check("header insert into empty old", () -> {
            DiffSummary s = summarize("", "a\nb\nc\n");
            assertEquals(List.of("@@ -0,0 +1,3 @@"), headers(s));
            Hunk hunk = s.hunks().get(0);
            assertEquals(0, hunk.oldStart());
            assertEquals(0, hunk.oldCount());
            assertEquals(1, hunk.newStart());
            assertEquals(3, hunk.newCount());
            assertEquals(3, hunk.added());
            assertEquals(0, hunk.removed());
        });
        check("header delete everything", () -> {
            DiffSummary s = summarize("a\nb\n", "");
            assertEquals(List.of("@@ -1,2 +0,0 @@"), headers(s));
            Hunk hunk = s.hunks().get(0);
            assertEquals(1, hunk.oldStart());
            assertEquals(2, hunk.oldCount());
            assertEquals(0, hunk.newStart());
            assertEquals(0, hunk.newCount());
        });
        check("header append at end", () -> assertEquals(
                List.of("@@ -1,2 +1,3 @@"), headers(summarize("a\nb\n", "a\nb\nc\n"))));
        check("header insert at start context zero", () -> {
            DiffSummary s = summarize("a\n", "x\na\n", 0);
            assertEquals(List.of("@@ -0,0 +1,1 @@"), headers(s));
            assertEquals(1, s.hunks().get(0).added());
        });
        check("header insert at end context zero", () -> assertEquals(
                List.of("@@ -2,0 +3,1 @@"), headers(summarize("a\nb\n", "a\nb\nx\n", 0))));
        check("header clamped at file start", () -> assertEquals(
                List.of("@@ -1,2 +1,2 @@"), headers(summarize("X\nb\n", "Y\nb\n", 5))));
        check("header clamped at file end", () -> assertEquals(
                List.of("@@ -1,6 +1,6 @@"),
                headers(summarize("a\nb\nc\nd\ne\nX\n", "a\nb\nc\nd\ne\nY\n", 10))));
        check("header context zero middle change", () -> assertEquals(
                List.of("@@ -3,1 +3,1 @@"),
                headers(summarize("a\nb\nc\nd\ne\n", "a\nb\nX\nd\ne\n", 0))));
        check("header context one middle change", () -> assertEquals(
                List.of("@@ -2,3 +2,3 @@"),
                headers(summarize("a\nb\nc\nd\ne\nf\n", "a\nb\nX\nd\ne\nf\n", 1))));
        check("header context one clamps at start", () -> assertEquals(
                List.of("@@ -1,2 +1,2 @@"),
                headers(summarize("a\nb\nc\nd\n", "X\nb\nc\nd\n", 1))));
        check("header deletion output numbers", () -> {
            DiffSummary s = summarize("a\nb\nc\nd\ne\n", "a\nb\nd\ne\n", 1);
            assertEquals(List.of("@@ -2,3 +2,2 @@"), headers(s));
            assertEquals(3, s.hunks().get(0).oldCount());
            assertEquals(2, s.hunks().get(0).newCount());
        });
    }

    // -- hunk grouping ------------------------------------------------------

    private static void groupingChecks() {
        check("grouping windows overlap merge", () -> assertEquals(
                List.of("@@ -1,6 +1,6 @@"),
                headers(summarize("a\nb\nc\nd\ne\nf\n", "a\nB\nc\nD\ne\nf\n"))));
        check("grouping merge at exactly two context lines", () -> {
            StringBuilder old = new StringBuilder();
            for (int i = 1; i < 10; i++) {
                old.append("l").append(i).append('\n');
            }
            String[] changed = new String[9];
            for (int i = 0; i < 9; i++) {
                changed[i] = "l" + (i + 1);
            }
            changed[0] = "X";
            changed[7] = "Y";
            DiffSummary s = summarize(old.toString(), String.join("\n", changed) + "\n", 3);
            assertEquals(List.of("@@ -1,9 +1,9 @@"), headers(s));
        });
        check("grouping splits with one more unchanged line", () -> {
            StringBuilder old = new StringBuilder();
            for (int i = 1; i < 11; i++) {
                old.append("l").append(i).append('\n');
            }
            String[] changed = new String[10];
            for (int i = 0; i < 10; i++) {
                changed[i] = "l" + (i + 1);
            }
            changed[0] = "X";
            changed[8] = "Y";
            DiffSummary s = summarize(old.toString(), String.join("\n", changed) + "\n", 3);
            assertEquals(List.of("@@ -1,4 +1,4 @@", "@@ -6,5 +6,5 @@"), headers(s));
            assertEquals(0, s.hunks().get(0).rangeStart());
            assertEquals(5, s.hunks().get(0).rangeEnd());
            assertEquals(6, s.hunks().get(1).rangeStart());
            assertEquals(12, s.hunks().get(1).rangeEnd());
        });
        check("grouping context one merge boundary", () -> assertEquals(
                List.of("@@ -1,4 +1,4 @@"),
                headers(summarize("1\n2\n3\n4\n", "X\n2\n3\nY\n", 1))));
        check("grouping context one split boundary", () -> assertEquals(
                List.of("@@ -1,2 +1,2 @@", "@@ -4,2 +4,2 @@"),
                headers(summarize("1\n2\n3\n4\n5\n", "X\n2\n3\n4\nY\n", 1))));
        check("grouping context zero keeps changes apart", () -> assertEquals(
                List.of("@@ -1,1 +1,1 @@", "@@ -5,1 +5,1 @@"),
                headers(summarize("a\nb\nc\nd\ne\n", "X\nb\nc\nd\nY\n", 0))));
        check("grouping adjacent changes merge at context zero", () -> assertEquals(
                List.of("@@ -2,2 +2,2 @@"),
                headers(summarize("a\nb\nc\nd\n", "a\nX\nY\nd\n", 0))));
        check("grouping distant changes produce two hunks", () -> {
            List<String> source = new ArrayList<>();
            List<String> changed = new ArrayList<>();
            for (int i = 1; i <= 20; i++) {
                source.add("line " + i);
                changed.add("line " + i);
            }
            changed.set(1, "changed 2");
            changed.set(15, "changed 16");
            DiffSummary s = summarize(String.join("\n", source) + "\n",
                    String.join("\n", changed) + "\n", 3);
            assertEquals(List.of("@@ -1,5 +1,5 @@", "@@ -13,7 +13,7 @@"), headers(s));
            assertEquals(0, s.hunks().get(0).rangeStart());
            assertEquals(6, s.hunks().get(0).rangeEnd());
            assertEquals(13, s.hunks().get(1).rangeStart());
            assertEquals(21, s.hunks().get(1).rangeEnd());
        });
        check("grouping three hunks count each change once", () -> {
            List<String> source = new ArrayList<>();
            List<String> changed = new ArrayList<>();
            for (int i = 1; i <= 30; i++) {
                source.add("line " + i);
                changed.add("line " + i);
            }
            changed.set(0, "changed 1");
            changed.set(12, "changed 13");
            changed.set(24, "changed 25");
            DiffSummary s = summarize(String.join("\n", source) + "\n",
                    String.join("\n", changed) + "\n", 2);
            assertEquals(3, s.hunks().size());
            assertEquals(3, s.added());
            assertEquals(3, s.removed());
            int added = 0;
            int removed = 0;
            for (Hunk hunk : s.hunks()) {
                added += hunk.added();
                removed += hunk.removed();
            }
            assertEquals(3, added);
            assertEquals(3, removed);
        });
        check("grouping hunk ranges cover every change", () -> {
            List<String> source = new ArrayList<>();
            List<String> changed = new ArrayList<>();
            for (int i = 1; i <= 40; i++) {
                source.add(Integer.toString(i));
                changed.add(Integer.toString(i));
            }
            changed.set(2, "X");
            changed.set(20, "Y");
            changed.set(38, "Z");
            TextFile old = file("old.txt", String.join("\n", source) + "\n");
            TextFile newFile = file("new.txt", String.join("\n", changed) + "\n");
            List<Op> ops = LcsDiff.buildScript(old.lines(), newFile.lines());
            DiffSummary s = DiffAnalyzer.buildSummary(old, newFile, ops, 3);
            boolean[] covered = new boolean[ops.size()];
            for (Hunk hunk : s.hunks()) {
                for (int i = hunk.rangeStart(); i < hunk.rangeEnd(); i++) {
                    covered[i] = true;
                }
            }
            for (int i = 0; i < ops.size(); i++) {
                if (ops.get(i).kind() != Op.EQUAL) {
                    assertTrue(covered[i], "change at op " + i + " is not covered");
                }
            }
        });
        check("grouping maximum context covers whole file", () -> assertEquals(
                List.of("@@ -1,5 +1,5 @@"),
                headers(summarize("a\nb\nc\nd\ne\n", "a\nb\nX\nd\ne\n", 1_000_000))));
    }

    // -- renderers ----------------------------------------------------------

    private static void renderChecks() {
        check("json quote plain ascii", () -> assertEquals("\"hello\"", Renderer.jsonQuote("hello")));
        check("json quote quotes and backslash", () -> assertEquals("\"a\\\"b\\\\c\"",
                Renderer.jsonQuote("a\"b\\c")));
        check("json quote control escapes", () -> assertEquals(
                "\"\\n\\r\\t\\b\\f\\u0001\"", Renderer.jsonQuote("\n\r\t\b\f\u0001")));
        check("json quote korean stays readable", () -> assertEquals("\"안녕🌟\"",
                Renderer.jsonQuote("안녕🌟")));
        check("json quote empty string", () -> assertEquals("\"\"", Renderer.jsonQuote("")));

        check("render diff identical is empty", () -> {
            DiffSummary s = summarize("a\nb\n", "a\nb\n");
            List<Op> ops = LcsDiff.buildScript(lines("a\nb\n"), lines("a\nb\n"));
            assertEquals("", Renderer.renderDiff(s, ops));
        });
        check("render diff both empty is empty", () -> {
            DiffSummary s = summarize("", "");
            assertEquals("", Renderer.renderDiff(s, List.of()));
        });
        check("render diff single replacement", () -> {
            DiffSummary s = summarize("a\nb\nc\n", "a\nX\nc\n");
            List<Op> ops = LcsDiff.buildScript(lines("a\nb\nc\n"), lines("a\nX\nc\n"));
            assertEquals("--- old.txt\n+++ new.txt\n@@ -1,3 +1,3 @@\n a\n-b\n+X\n c\n",
                    Renderer.renderDiff(s, ops));
        });
        check("render diff insert into empty file", () -> {
            DiffSummary s = summarize("", "a\nb\n");
            List<Op> ops = LcsDiff.buildScript(List.of(), lines("a\nb\n"));
            assertEquals("--- old.txt\n+++ new.txt\n@@ -0,0 +1,2 @@\n+a\n+b\n",
                    Renderer.renderDiff(s, ops));
        });
        check("render diff custom names in header", () -> {
            TextFile old = file("samples/이전.txt", "a\n");
            TextFile newFile = file("<stdin>", "b\n");
            List<Op> ops = LcsDiff.buildScript(old.lines(), newFile.lines());
            DiffSummary s = DiffAnalyzer.buildSummary(old, newFile, ops, 3);
            assertTrue(Renderer.renderDiff(s, ops).startsWith("--- samples/이전.txt\n+++ <stdin>\n"),
                    Renderer.renderDiff(s, ops));
        });
        check("render diff no newline marker on both lines", () -> {
            DiffSummary s = summarize("a\nb", "a\nc");
            List<Op> ops = LcsDiff.buildScript(lines("a\nb"), lines("a\nc"));
            assertEquals("--- old.txt\n+++ new.txt\n@@ -1,2 +1,2 @@\n a\n-b\n"
                    + "\\ No newline at end of file\n+c\n\\ No newline at end of file\n",
                    Renderer.renderDiff(s, ops));
        });
        check("render diff no newline marker on added line only", () -> {
            DiffSummary s = summarize("a\n", "a\nb");
            List<Op> ops = LcsDiff.buildScript(lines("a\n"), lines("a\nb"));
            assertEquals("--- old.txt\n+++ new.txt\n@@ -1,1 +1,2 @@\n a\n+b\n"
                    + "\\ No newline at end of file\n", Renderer.renderDiff(s, ops));
        });
        check("render diff newline added to last line", () -> {
            DiffSummary s = summarize("a\nb", "a\nb\n");
            List<Op> ops = LcsDiff.buildScript(lines("a\nb"), lines("a\nb\n"));
            assertEquals("--- old.txt\n+++ new.txt\n@@ -1,2 +1,2 @@\n a\n-b\n"
                    + "\\ No newline at end of file\n+b\n", Renderer.renderDiff(s, ops));
        });
        check("render diff no newline marker on equal context line", () -> {
            DiffSummary s = summarize("x\na", "y\na");
            List<Op> ops = LcsDiff.buildScript(lines("x\na"), lines("y\na"));
            assertEquals("--- old.txt\n+++ new.txt\n@@ -1,2 +1,2 @@\n-x\n+y\n a\n"
                    + "\\ No newline at end of file\n", Renderer.renderDiff(s, ops));
        });
        check("render diff two hunks in order", () -> {
            List<String> source = new ArrayList<>();
            List<String> changed = new ArrayList<>();
            for (int i = 1; i <= 12; i++) {
                source.add("l" + i);
                changed.add("l" + i);
            }
            changed.set(0, "X");
            changed.set(11, "Y");
            String oldText = String.join("\n", source) + "\n";
            String newText = String.join("\n", changed) + "\n";
            DiffSummary s = summarize(oldText, newText, 1);
            List<Op> ops = LcsDiff.buildScript(lines(oldText), lines(newText));
            String diff = Renderer.renderDiff(s, ops);
            assertTrue(diff.contains("@@ -1,2 +1,2 @@\n-l1\n+X\n l2\n"), diff);
            assertTrue(diff.contains("@@ -11,2 +11,2 @@\n l11\n-l12\n+Y\n"), diff);
            assertEquals(4, diff.split("@@", -1).length - 1);
        });
        check("render diff keeps korean content", () -> {
            DiffSummary s = summarize("안녕\n", "반가워\n");
            List<Op> ops = LcsDiff.buildScript(lines("안녕\n"), lines("반가워\n"));
            assertTrue(Renderer.renderDiff(s, ops).contains("+반가워\n"),
                    Renderer.renderDiff(s, ops));
        });
        check("render diff always uses lf", () -> {
            DiffSummary s = summarize("a\r\nb\r\n", "a\r\nc\r\n");
            List<Op> ops = LcsDiff.buildScript(lines("a\r\nb\r\n"), lines("a\r\nc\r\n"));
            assertTrue(!Renderer.renderDiff(s, ops).contains("\r"), "carriage return leaked");
        });

        check("render stats layout", () -> {
            DiffSummary s = summarize("a\nb\nc\n", "a\nX\nc\n");
            assertEquals("old           old.txt\n"
                    + "new           new.txt\n"
                    + "identical     no\n"
                    + "context       3\n"
                    + "oldLines      3\n"
                    + "newLines      3\n"
                    + "added         1\n"
                    + "removed       1\n"
                    + "unchanged     2\n"
                    + "hunks         1\n"
                    + "  hunk 1  @@ -1,3 +1,3 @@  added 1 removed 1\n",
                    Renderer.renderStats(s));
        });
        check("render stats identical files", () -> {
            DiffSummary s = summarize("a\nb\n", "a\nb\n");
            assertEquals("old           old.txt\n"
                    + "new           new.txt\n"
                    + "identical     yes\n"
                    + "context       3\n"
                    + "oldLines      2\n"
                    + "newLines      2\n"
                    + "added         0\n"
                    + "removed       0\n"
                    + "unchanged     2\n"
                    + "hunks         0\n", Renderer.renderStats(s));
        });
        check("render stats numbers multiple hunks", () -> {
            List<String> source = new ArrayList<>();
            List<String> changed = new ArrayList<>();
            for (int i = 1; i <= 13; i++) {
                source.add("l" + i);
                changed.add("l" + i);
            }
            changed.set(0, "X");
            changed.set(12, "Y");
            DiffSummary s = summarize(String.join("\n", source) + "\n",
                    String.join("\n", changed) + "\n", 1);
            String stats = Renderer.renderStats(s);
            assertTrue(stats.contains("  hunk 1  @@ -1,2 +1,2 @@  added 1 removed 1\n"), stats);
            assertTrue(stats.contains("  hunk 2  @@ -12,2 +12,2 @@  added 1 removed 1\n"), stats);
        });
        check("render stats counts do not depend on context", () -> {
            DiffSummary zero = summarize("a\nb\nc\nd\ne\n", "a\nX\nc\nd\nY\n", 0);
            DiffSummary two = summarize("a\nb\nc\nd\ne\n", "a\nX\nc\nd\nY\n", 2);
            assertTrue(Renderer.renderStats(zero).contains("context       0\n"), "context 0");
            assertTrue(Renderer.renderStats(two).contains("context       2\n"), "context 2");
            assertEquals(2, zero.added());
            assertEquals(2, zero.removed());
            assertEquals(3, zero.unchanged());
            assertEquals(2, two.added());
            assertEquals(2, two.removed());
            assertEquals(3, two.unchanged());
        });

        check("render json exact layout", () -> {
            DiffSummary s = summarize("a\n", "b\n");
            assertEquals("{\n"
                    + "  \"old\": \"old.txt\",\n"
                    + "  \"new\": \"new.txt\",\n"
                    + "  \"identical\": false,\n"
                    + "  \"context\": 3,\n"
                    + "  \"oldLines\": 1,\n"
                    + "  \"newLines\": 1,\n"
                    + "  \"added\": 1,\n"
                    + "  \"removed\": 1,\n"
                    + "  \"unchanged\": 0,\n"
                    + "  \"hunkCount\": 1,\n"
                    + "  \"hunks\": [\n"
                    + "    {\n"
                    + "      \"oldStart\": 1,\n"
                    + "      \"oldCount\": 1,\n"
                    + "      \"newStart\": 1,\n"
                    + "      \"newCount\": 1,\n"
                    + "      \"added\": 1,\n"
                    + "      \"removed\": 1\n"
                    + "    }\n"
                    + "  ]\n"
                    + "}\n", Renderer.renderJson(s));
        });
        check("render json identical files empty hunks", () -> {
            DiffSummary s = summarize("a\n", "a\n");
            String json = Renderer.renderJson(s);
            assertTrue(json.contains("  \"identical\": true,\n"), json);
            assertTrue(json.contains("  \"hunkCount\": 0,\n"), json);
            assertTrue(json.contains("  \"hunks\": []\n"), json);
        });
        check("render json escapes names and keeps korean", () -> {
            TextFile old = file("옛 \"이름\".txt", "a\n");
            TextFile newFile = file("새\\파일.txt", "b\n");
            List<Op> ops = LcsDiff.buildScript(old.lines(), newFile.lines());
            DiffSummary s = DiffAnalyzer.buildSummary(old, newFile, ops, 3);
            String json = Renderer.renderJson(s);
            assertTrue(json.contains("\"old\": \"옛 \\\"이름\\\".txt\","), json);
            assertTrue(json.contains("\"new\": \"새\\\\파일.txt\","), json);
        });
        check("render json multiple hunks", () -> {
            List<String> source = new ArrayList<>();
            List<String> changed = new ArrayList<>();
            for (int i = 1; i <= 13; i++) {
                source.add("l" + i);
                changed.add("l" + i);
            }
            changed.set(0, "X");
            changed.set(12, "Y");
            DiffSummary s = summarize(String.join("\n", source) + "\n",
                    String.join("\n", changed) + "\n", 1);
            String json = Renderer.renderJson(s);
            assertTrue(json.contains("  \"hunkCount\": 2,\n"), json);
            assertTrue(json.contains("      \"oldStart\": 1,\n"), json);
            assertTrue(json.contains("      \"oldStart\": 12,\n"), json);
        });
    }

    // -- CLI: usage and help ------------------------------------------------

    private static void cliUsageChecks() {
        check("cli help long option", () -> {
            CliResult r = runCli("--help");
            assertEquals(0, r.status());
            assertEquals(Cli.USAGE, r.out());
            assertEquals("", r.err());
        });
        check("cli help short option", () -> {
            CliResult r = runCli("-h");
            assertEquals(0, r.status());
            assertEquals(Cli.USAGE, r.out());
        });
        check("cli help ignores file count", () -> {
            CliResult r = runCli("--help", "only-one");
            assertEquals(0, r.status());
            assertEquals(Cli.USAGE, r.out());
        });
        check("cli usage lists options", () -> {
            assertTrue(Cli.USAGE.contains("Usage: unidiff [options] OLD NEW"), "usage line");
            assertTrue(Cli.USAGE.contains("-U, --context N"), "context option");
            assertTrue(Cli.USAGE.contains("--json"), "json option");
            assertTrue(Cli.USAGE.contains("--stats"), "stats option");
            assertTrue(Cli.USAGE.contains(
                    "Exit status: 0 no differences, 1 differences found, 2 usage error,"),
                    "exit status line");
        });
        check("cli no arguments", () -> {
            CliResult r = runCli();
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: expected two input files, got 0.\n"
                    + "Try 'unidiff --help' for more information.\n", r.err());
        });
        check("cli one file", () -> {
            CliResult r = runCli("one.txt");
            assertEquals(2, r.status());
            assertTrue(r.err().contains("Error: expected two input files, got 1."), r.err());
        });
        check("cli three files", () -> {
            CliResult r = runCli("a", "b", "c");
            assertEquals(2, r.status());
            assertTrue(r.err().contains("Error: expected two input files, got 3."), r.err());
        });
        check("cli unknown long option", () -> {
            CliResult r = runCli("--colour", "a", "b");
            assertEquals(2, r.status());
            assertTrue(r.err().startsWith("Error: unknown option '--colour'.\n"), r.err());
            assertTrue(r.err().contains("Try 'unidiff --help' for more information."), r.err());
        });
        check("cli unknown short option", () -> {
            CliResult r = runCli("-x", "a", "b");
            assertEquals(2, r.status());
            assertTrue(r.err().contains("Error: unknown option '-x'."), r.err());
        });
        check("cli missing context value short", () -> {
            CliResult r = runCli("a", "b", "-U");
            assertEquals(2, r.status());
            assertTrue(r.err().contains("Error: option '-U' requires a value."), r.err());
        });
        check("cli missing context value long", () -> {
            CliResult r = runCli("a", "b", "--context");
            assertEquals(2, r.status());
            assertTrue(r.err().contains("Error: option '--context' requires a value."), r.err());
        });
        check("cli invalid context words", () -> {
            for (String value : new String[] {"abc", "-1", "+1", "1.5", "1 2", " 3"}) {
                CliResult r = runCli("--context", value, "a", "b");
                assertEquals(2, r.status());
                assertTrue(r.err().contains("Error: invalid context length '" + value
                        + "': expected a non-negative integer."), r.err());
            }
        });
        check("cli invalid context equals empty", () -> {
            CliResult r = runCli("--context=", "a", "b");
            assertEquals(2, r.status());
            assertTrue(r.err().contains(
                    "Error: invalid context length '': expected a non-negative integer."), r.err());
        });
        check("cli invalid context too large", () -> {
            CliResult r = runCli("--context=1000001", "a", "b");
            assertEquals(2, r.status());
            assertTrue(r.err().contains(
                    "Error: invalid context length '1000001': expected a non-negative integer."),
                    r.err());
        });
        check("cli json and stats cannot be combined", () -> {
            CliResult r = runCli("--json", "--stats", "a", "b");
            assertEquals(2, r.status());
            assertTrue(r.err().contains(
                    "Error: options '--json' and '--stats' cannot be used together."), r.err());
        });
        check("cli both files stdin is usage error", () -> {
            CliResult r = runCli("a\n".getBytes(StandardCharsets.UTF_8), "-", "-");
            assertEquals(2, r.status());
            assertTrue(r.err().contains(
                    "Error: only one input may be read from standard input."), r.err());
        });
    }

    // -- CLI: diff output ---------------------------------------------------

    private static void cliDiffChecks() throws Exception {
        String oldPath = writeText("cli-old.txt", "a\nb\nc\n");
        String newPath = writeText("cli-new.txt", "a\nX\nc\n");
        String samePath = writeText("cli-same.txt", "a\nb\nc\n");

        check("cli differences exit one and print diff", () -> {
            CliResult r = runCli(oldPath, newPath);
            assertEquals(1, r.status());
            assertEquals("", r.err());
            assertEquals("--- " + oldPath + "\n+++ " + newPath
                    + "\n@@ -1,3 +1,3 @@\n a\n-b\n+X\n c\n", r.out());
        });
        check("cli identical files exit zero and print nothing", () -> {
            CliResult r = runCli(oldPath, samePath);
            assertEquals(0, r.status());
            assertEquals("", r.out());
            assertEquals("", r.err());
        });
        check("cli stats exits one on differences", () -> {
            CliResult r = runCli("--stats", oldPath, newPath);
            assertEquals(1, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().contains("identical     no\n"), r.out());
            assertTrue(r.out().contains("added         1\n"), r.out());
            assertTrue(r.out().contains("removed       1\n"), r.out());
            assertTrue(r.out().contains("hunks         1\n"), r.out());
            assertTrue(r.out().contains("  hunk 1  @@ -1,3 +1,3 @@  added 1 removed 1\n"), r.out());
        });
        check("cli stats exits zero when identical", () -> {
            CliResult r = runCli("--stats", oldPath, samePath);
            assertEquals(0, r.status());
            assertTrue(r.out().contains("identical     yes\n"), r.out());
            assertTrue(r.out().contains("hunks         0\n"), r.out());
        });
        check("cli json exits one on differences", () -> {
            CliResult r = runCli("--json", oldPath, newPath);
            assertEquals(1, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().contains("  \"identical\": false,\n"), r.out());
            assertTrue(r.out().contains("  \"added\": 1,\n"), r.out());
            assertTrue(r.out().contains("  \"removed\": 1,\n"), r.out());
            assertTrue(r.out().contains("  \"hunkCount\": 1,\n"), r.out());
        });
        check("cli json exits zero when identical", () -> {
            CliResult r = runCli("--json", oldPath, samePath);
            assertEquals(0, r.status());
            assertTrue(r.out().contains("  \"identical\": true,\n"), r.out());
            assertTrue(r.out().contains("  \"hunks\": []\n"), r.out());
        });
        check("cli context zero short option", () -> {
            CliResult r = runCli("-U", "0", oldPath, newPath);
            assertEquals(1, r.status());
            assertEquals("--- " + oldPath + "\n+++ " + newPath
                    + "\n@@ -2,1 +2,1 @@\n-b\n+X\n", r.out());
        });
        check("cli context option forms agree", () -> {
            String shortForm = runCli("-U", "1", oldPath, newPath).out();
            String longForm = runCli("--context", "1", oldPath, newPath).out();
            String equalsForm = runCli("--context=1", oldPath, newPath).out();
            assertEquals(shortForm, longForm);
            assertEquals(longForm, equalsForm);
        });
        check("cli options may follow files", () -> {
            CliResult r = runCli(oldPath, newPath, "--stats");
            assertEquals(1, r.status());
            assertTrue(r.out().contains("oldLines      3\n"), r.out());
        });
        check("cli double dash ends options", () -> {
            String weird = writeText("-odd.txt", "a\nb\nc\n");
            CliResult r = runCli("--stats", "--", oldPath, weird);
            assertEquals(0, r.status());
            assertTrue(r.out().contains("identical     yes\n"), r.out());
        });
        check("cli double dash then dash is stdin", () -> {
            CliResult r = runCli("a\nb\nc\n".getBytes(StandardCharsets.UTF_8),
                    "--", "-", newPath);
            assertEquals(1, r.status());
            assertTrue(r.out().startsWith("--- <stdin>\n"), r.out());
        });
        check("cli crlf and lf files are identical", () -> {
            String crlf = writeText("cli-crlf.txt", "a\r\nb\r\nc\r\n");
            CliResult r = runCli(oldPath, crlf);
            assertEquals(0, r.status());
            assertEquals("", r.out());
        });
        check("cli bom is ignored", () -> {
            String bom = writeBytes("cli-bom.txt",
                    new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a', '\n', 'b', '\n',
                            'c', '\n'});
            CliResult r = runCli(oldPath, bom);
            assertEquals(0, r.status());
            assertEquals("", r.out());
        });
        check("cli no newline marker in output", () -> {
            String noNewline = writeText("cli-nonewline.txt", "a\nb\nc");
            CliResult r = runCli(oldPath, noNewline);
            assertEquals(1, r.status());
            assertTrue(r.out().contains("-c\n+c\n\\ No newline at end of file\n"), r.out());
        });
        check("cli korean content and names", () -> {
            String oldKo = writeText("옛.txt", "안녕\n");
            String newKo = writeText("새.txt", "반가워\n");
            CliResult r = runCli("--json", oldKo, newKo);
            assertEquals(1, r.status());
            assertTrue(r.out().contains("옛.txt"), r.out());
            assertTrue(r.out().contains("새.txt"), r.out());
        });
    }

    // -- CLI: stdin ---------------------------------------------------------

    private static void cliStdinChecks() throws Exception {
        String newPath = writeText("cli-stdin-new.txt", "a\nX\nc\n");
        String oldPath = writeText("cli-stdin-old.txt", "a\nb\nc\n");

        check("cli stdin as old file", () -> {
            CliResult r = runCli("a\nb\nc\n".getBytes(StandardCharsets.UTF_8), "-", newPath);
            assertEquals(1, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().startsWith("--- <stdin>\n"), r.out());
            assertTrue(r.out().contains("-b\n+X\n"), r.out());
        });
        check("cli stdin as new file", () -> {
            CliResult r = runCli("a\nX\nc\n".getBytes(StandardCharsets.UTF_8), oldPath, "-");
            assertEquals(1, r.status());
            assertTrue(r.out().contains("+++ <stdin>\n"), r.out());
        });
        check("cli stdin identical", () -> {
            CliResult r = runCli("a\nb\nc\n".getBytes(StandardCharsets.UTF_8), oldPath, "-");
            assertEquals(0, r.status());
            assertEquals("", r.out());
        });
        check("cli stdin named in stats", () -> {
            CliResult r = runCli("a\nb\nc\n".getBytes(StandardCharsets.UTF_8),
                    "--stats", "-", newPath);
            assertEquals(1, r.status());
            assertTrue(r.out().contains("old           <stdin>\n"), r.out());
        });
        check("cli stdin invalid utf8", () -> {
            CliResult r = runCli(new byte[] {'a', '\n', (byte) 0xFF, '\n'}, "-", newPath);
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 2).\n", r.err());
        });
    }

    // -- CLI: input errors --------------------------------------------------

    private static void cliInputErrorChecks() throws Exception {
        String oldPath = writeText("cli-err-old.txt", "a\nb\nc\n");
        String newPath = writeText("cli-err-new.txt", "a\nX\nc\n");

        check("cli missing old file", () -> {
            String missing = tempDir.resolve("cli-missing.txt").toString();
            CliResult r = runCli(missing, newPath);
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertTrue(r.err().startsWith("Error: cannot read '" + missing + "': "), r.err());
            assertTrue(r.err().contains("No such file or directory"), r.err());
            assertTrue(!r.err().contains("Try 'unidiff --help'"), r.err());
        });
        check("cli missing new file", () -> {
            String missing = tempDir.resolve("cli-missing-new.txt").toString();
            CliResult r = runCli(oldPath, missing);
            assertEquals(3, r.status());
            assertTrue(r.err().contains("cannot read '" + missing + "'"), r.err());
        });
        check("cli invalid utf8 file", () -> {
            String bad = writeBytes("cli-bad-utf8.txt",
                    new byte[] {'a', '\n', 'b', (byte) 0xFF, '\n'});
            CliResult r = runCli(oldPath, bad);
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '" + bad + "' is not valid UTF-8 (byte offset 3).\n", r.err());
        });
        check("cli too large inputs", () -> {
            StringBuilder oldBuilder = new StringBuilder();
            StringBuilder newBuilder = new StringBuilder();
            for (int i = 0; i < 4001; i++) {
                oldBuilder.append("old-").append(i).append('\n');
            }
            for (int i = 0; i < 4000; i++) {
                newBuilder.append("new-").append(i).append('\n');
            }
            String oldBig = writeText("cli-big-old.txt", oldBuilder.toString());
            String newBig = writeText("cli-big-new.txt", newBuilder.toString());
            CliResult r = runCli(oldBig, newBig);
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: comparison needs an LCS table of 16012002 cells "
                    + "(limit 16000000).\n", r.err());
        });
        check("cli read error names first missing file", () -> {
            String missing = tempDir.resolve("cli-first.txt").toString();
            CliResult r = runCli(missing, oldPath);
            assertEquals(3, r.status());
            assertTrue(r.err().contains("'" + missing + "'"), r.err());
        });
    }
}
