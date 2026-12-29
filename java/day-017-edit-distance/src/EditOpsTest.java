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
import java.util.Random;

/**
 * Day 17 — tests for the edit-distance DP table, alignment and tie-break,
 * limits, source decoding, script parsing, the engine, the two reports and
 * the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out EditOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class EditOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private EditOpsTest() {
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
        tempDir = Files.createTempDirectory("editops-test-");
        helperChecks();
        basicDistanceChecks();
        alignmentChecks();
        tieBreakChecks();
        stateAndCounterChecks();
        limitChecks();
        randomizedChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
        reportChecks();
        jsonChecks();
        cliUsageChecks();
        cliRunChecks();
        cliInputChecks();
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

    private static void assertFalse(boolean condition, String message) {
        if (condition) {
            throw new AssertionError(message);
        }
    }

    private static void assertEditError(Check body, String expectedMessage) {
        try {
            body.run();
        } catch (EditException e) {
            if (!expectedMessage.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected EditException but got " + thrown);
        }
        throw new AssertionError("expected EditException to be thrown");
    }

    private static void assertScriptError(Check body, int line, int column, String message) {
        try {
            body.run();
        } catch (ScriptException e) {
            if (e.line() != line || e.column() != column) {
                throw new AssertionError("expected position " + line + ":" + column + " but was "
                        + e.line() + ":" + e.column() + " (" + e.getMessage() + ")");
            }
            if (!message.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + message + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected ScriptException but got " + thrown);
        }
        throw new AssertionError("expected ScriptException to be thrown");
    }

    private static List<Op> parse(String script) throws ScriptException {
        return ScriptParser.parse(SourceReader.splitLines(script));
    }

    private static RunResult runScript(String script) throws ScriptException {
        return Engine.execute(parse(script));
    }

    private static CliResult cli(String[] args, byte[] stdinBytes) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err, new ByteArrayInputStream(stdinBytes));
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static CliResult cli(String... args) {
        return cli(args, new byte[0]);
    }

    private static CliResult cliScript(String script) {
        return cli(new String[0], script.getBytes(StandardCharsets.UTF_8));
    }

    private static Path write(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path;
    }

    private static EditDistance solver(String a, String b, long ins, long dele, long sub) {
        EditDistance solver = new EditDistance();
        solver.setA(a);
        solver.setB(b);
        solver.setCosts(ins, dele, sub);
        return solver;
    }

    private static EditDistance solver(String a, String b) {
        return solver(a, b, 1, 1, 1);
    }

    private static List<String> rowTokens(String row) {
        if (row.endsWith(":")) {
            return List.of();
        }
        int colon = row.indexOf(": ");
        if (colon < 0) {
            throw new AssertionError("row has no ': ': <" + row + ">");
        }
        return Arrays.asList(row.substring(colon + 2).split(" ", -1));
    }

    /** Verifies that applying the alignment rebuilds B and costs the distance. */
    private static void verifyAlignment(String a, String b, long ins, long dele, long sub,
            long expectedDistance) {
        EditDistance aligner = solver(a, b, ins, dele, sub);
        List<String> rows = aligner.align();
        assertEquals(3, rows.size());
        List<String> source = rowTokens(rows.get(0));
        List<String> symbol = rowTokens(rows.get(1));
        List<String> target = rowTokens(rows.get(2));
        assertEquals(source.size(), symbol.size());
        assertEquals(symbol.size(), target.size());

        StringBuilder rebuilt = new StringBuilder();
        long cost = 0;
        for (int index = 0; index < source.size(); index++) {
            String s = source.get(index);
            String k = symbol.get(index);
            String t = target.get(index);
            switch (k) {
                case "|" -> {
                    assertEquals(s, t);
                    rebuilt.append(s);
                }
                case "*" -> {
                    assertFalse(s.equals(t), "replace with equal characters");
                    assertFalse(s.equals("-"), "replace source gap");
                    assertFalse(t.equals("-"), "replace target gap");
                    rebuilt.append(t);
                    cost += sub;
                }
                case "<" -> {
                    assertEquals("-", t);
                    cost += dele;
                }
                case ">" -> {
                    assertEquals("-", s);
                    rebuilt.append(t);
                    cost += ins;
                }
                default -> throw new AssertionError("unknown symbol <" + k + ">");
            }
        }
        assertEquals(b, rebuilt.toString());
        assertEquals(expectedDistance, cost);

        EditDistance opRunner = solver(a, b, ins, dele, sub);
        List<String> ops = opRunner.opsLines();
        assertEquals(source.size(), ops.size());
        for (int index = 0; index < ops.size(); index++) {
            assertTrue(ops.get(index).startsWith((index + 1) + ": "),
                    "ops line " + (index + 1) + " numbered");
        }
    }

    private static long reference(String a, String b, long ins, long dele, long sub) {
        int[] x = a.codePoints().toArray();
        int[] y = b.codePoints().toArray();
        Long[][] memo = new Long[x.length + 1][y.length + 1];
        return refRec(x, y, 0, 0, ins, dele, sub, memo);
    }

    private static long refRec(int[] x, int[] y, int i, int j, long ins, long dele, long sub,
            Long[][] memo) {
        if (memo[i][j] != null) {
            return memo[i][j];
        }
        long result;
        if (i == x.length) {
            result = (long) (y.length - j) * ins;
        } else if (j == y.length) {
            result = (long) (x.length - i) * dele;
        } else {
            long best = refRec(x, y, i + 1, j, ins, dele, sub, memo) + dele;
            long insert = refRec(x, y, i, j + 1, ins, dele, sub, memo) + ins;
            if (insert < best) {
                best = insert;
            }
            long diagonal = refRec(x, y, i + 1, j + 1, ins, dele, sub, memo)
                    + (x[i] == y[j] ? 0L : sub);
            if (diagonal < best) {
                best = diagonal;
            }
            result = best;
        }
        memo[i][j] = result;
        return result;
    }

    // -- helper checks ------------------------------------------------------

    private static void helperChecks() {
        check("format row non-empty", () ->
                assertEquals("A: a b", EditDistance.formatRow("A", List.of("a", "b"))));
        check("format row empty", () ->
                assertEquals("A:", EditDistance.formatRow("A", List.of())));
        check("json quote plain", () ->
                assertEquals("\"abc\"", Report.jsonQuote("abc")));
        check("json quote escapes", () ->
                assertEquals("\"a\\\"b\\\\c\\n\\r\\t\\b\\f\"",
                        Report.jsonQuote("a\"b\\c\n\r\t\b\f")));
        check("json quote control", () ->
                assertEquals("\"\\u0000\\u0001\\u001f\"", Report.jsonQuote("\u0000\u0001\u001f")));
        check("json quote keeps unicode", () ->
                assertEquals("\"안녕👋\ue000\"", Report.jsonQuote("안녕👋\ue000")));
        check("json quote empty", () -> assertEquals("\"\"", Report.jsonQuote("")));
    }

    // -- basic distance -----------------------------------------------------

    private static void basicDistanceChecks() {
        check("kitten sitting distance", () ->
                assertEquals("3", solver("kitten", "sitting").distance()));
        check("kitten sitting lastDistance", () -> {
            EditDistance ed = solver("kitten", "sitting");
            ed.distance();
            assertEquals(3L, ed.lastDistance());
        });
        check("identical ascii, hangul, emoji", () -> {
            assertEquals("0", solver("", "").distance());
            assertEquals("0", solver("a", "a").distance());
            assertEquals("0", solver("안녕하세요", "안녕하세요").distance());
            assertEquals("0", solver("👋👋", "👋👋").distance());
        });
        check("both empty", () -> assertEquals("0", solver("", "").distance()));
        check("insert only", () -> assertEquals("3", solver("", "abc").distance()));
        check("delete only", () -> assertEquals("3", solver("abc", "").distance()));
        check("single substitution", () -> assertEquals("1", solver("a", "b").distance()));
        check("hangul single substitution", () ->
                assertEquals("1", solver("안녕하", "안녕히").distance()));
        check("emoji are single code points", () -> {
            EditDistance ed = solver("a👋b", "a👍b");
            assertEquals("1", ed.distance());
            assertEquals(3, ed.lenA());
            assertEquals(3, ed.lenB());
        });
        check("u+e000 and emoji distinct", () -> {
            assertEquals("1", solver("\ue000", "👋").distance());
            assertEquals(List.of("0: 0 1", "1(\ue000): 1 1"),
                    solver("\ue000", "👋").table());
        });
        check("embedded NUL code point", () -> {
            assertEquals("1", solver("a\u0000b", "a\u0000c").distance());
            assertEquals("1", solver("a\u0000b", "ab").distance());
        });
        check("weighted kitten cost", () ->
                assertEquals("10", solver("kitten", "sitting", 2, 3, 4).distance()));
        check("substitution cheaper", () -> {
            EditDistance ed = solver("ab", "cd", 5, 7, 3);
            assertEquals("6", ed.distance());
            assertEquals(List.of("1: replace a->c", "2: replace b->d"), ed.opsLines());
        });
        check("delete plus insert cheaper", () ->
                assertEquals("4", solver("ab", "cd", 1, 1, 10).distance()));
        check("zero costs", () -> {
            assertEquals("0", solver("abc", "xyz", 0, 0, 0).distance());
            assertEquals("0", solver("abc", "", 5, 0, 5).distance());
        });
        check("free insertions", () ->
                assertEquals("0", solver("abc", "abcabc", 0, 5, 5).distance()));
        check("maximum cost boundary", () ->
                assertEquals("1000000000", solver("a", "b", 1000000000L, 1000000000L,
                        1000000000L).distance()));
        check("large distance fits in 64-bit", () ->
                assertEquals("3000000000", solver("abc", "", 1, 1000000000L, 1).distance()));
    }

    // -- alignment and script -----------------------------------------------

    private static void alignmentChecks() {
        check("kitten alignment rows", () ->
                assertEquals(List.of("source: k i t t e n -", "symbol: * | | | * | >",
                        "target: s i t t i n g"), solver("kitten", "sitting").align()));
        check("kitten ops lines", () ->
                assertEquals(List.of("1: replace k->s", "2: keep i", "3: keep t", "4: keep t",
                        "5: replace e->i", "6: keep n", "7: insert g"),
                        solver("kitten", "sitting").opsLines()));
        check("kitten table rows", () ->
                assertEquals(List.of("0: 0 1 2 3 4 5 6 7", "1(k): 1 1 2 3 4 5 6 7",
                        "2(i): 2 2 1 2 3 4 5 6", "3(t): 3 3 2 1 2 3 4 5",
                        "4(t): 4 4 3 2 1 2 3 4", "5(e): 5 5 4 3 2 2 3 4",
                        "6(n): 6 6 5 4 3 3 2 3"), solver("kitten", "sitting").table()));
        check("empty alignment", () -> {
            EditDistance ed = solver("", "");
            assertEquals(List.of("source:", "symbol:", "target:"), ed.align());
            assertEquals(List.of(), ed.opsLines());
            assertEquals(List.of("0: 0"), ed.table());
        });
        check("insert alignment", () -> {
            EditDistance ed = solver("", "abc");
            assertEquals(List.of("source: - - -", "symbol: > > >", "target: a b c"),
                    ed.align());
            assertEquals(List.of("1: insert a", "2: insert b", "3: insert c"), ed.opsLines());
            assertEquals(List.of("0: 0 1 2 3"), ed.table());
        });
        check("delete alignment", () -> {
            EditDistance ed = solver("abc", "");
            assertEquals(List.of("source: a b c", "symbol: < < <", "target: - - -"),
                    ed.align());
            assertEquals(List.of("1: delete a", "2: delete b", "3: delete c"), ed.opsLines());
            assertEquals(List.of("0: 0", "1(a): 1", "2(b): 2", "3(c): 3"), ed.table());
        });
        check("identical alignment keeps", () -> {
            EditDistance ed = solver("abc", "abc");
            assertEquals(List.of("source: a b c", "symbol: | | |", "target: a b c"), ed.align());
            assertEquals(List.of("1: keep a", "2: keep b", "3: keep c"), ed.opsLines());
        });
        check("unicode alignment columns", () -> {
            EditDistance ed = solver("안녕👋", "안녕-");
            assertEquals("1", ed.distance());
            assertEquals(List.of("source: 안 녕 👋", "symbol: | | *", "target: 안 녕 -"),
                    ed.align());
            assertEquals(List.of("1: keep 안", "2: keep 녕", "3: replace 👋->-"), ed.opsLines());
        });
        check("table row label emoji", () ->
                assertEquals(List.of("0: 0 1", "1(👋): 1 1"), solver("👋", "a").table()));
        check("dump default", () ->
                assertEquals(List.of("A:", "B:", "costs: 1 1 1"), new EditDistance().dumpLines()));
        check("dump values", () ->
                assertEquals(List.of("A: a b", "B: 안 👋", "costs: 2 3 4"),
                        solver("ab", "안👋", 2, 3, 4).dumpLines()));
    }

    // -- tie-break ----------------------------------------------------------

    private static void tieBreakChecks() {
        check("diagonal wins over delete and insert", () -> {
            EditDistance ed = solver("ab", "ba");
            assertEquals("2", ed.distance());
            assertEquals(List.of("1: replace a->b", "2: replace b->a"), ed.opsLines());
        });
        check("keep at end then insert at front", () -> {
            EditDistance ed = solver("a", "aa");
            assertEquals(List.of("source: - a", "symbol: > |", "target: a a"), ed.align());
            assertEquals(List.of("1: insert a", "2: keep a"), ed.opsLines());
            assertEquals(List.of("source: - a", "symbol: > |", "target: b a"),
                    solver("a", "ba").align());
        });
        check("keep at end then delete at front", () -> {
            EditDistance ed = solver("aa", "a");
            assertEquals(List.of("source: a a", "symbol: < |", "target: - a"), ed.align());
            assertEquals(List.of("1: delete a", "2: keep a"), ed.opsLines());
            assertEquals(List.of("source: b a", "symbol: < |", "target: - a"),
                    solver("ba", "a").align());
            assertEquals(List.of("source: a b", "symbol: < |", "target: - b"),
                    solver("ab", "b").align());
        });
        check("delete chosen before insert on a tie", () -> {
            EditDistance ed = solver("ab", "ba", 1, 1, 10);
            assertEquals("2", ed.distance());
            assertEquals(List.of("source: - a b", "symbol: > | <", "target: b a -"), ed.align());
            assertEquals(List.of("1: insert b", "2: keep a", "3: delete b"), ed.opsLines());
        });
        check("zero cost tie prefers replace over delete", () -> {
            EditDistance ed = solver("ab", "a", 0, 0, 0);
            assertEquals("0", ed.distance());
            assertEquals(List.of("1: delete a", "2: replace b->a"), ed.opsLines());
        });
        check("zero cost tie keeps equal characters", () ->
                assertEquals(List.of("1: delete b", "2: keep a"),
                        solver("ba", "a", 0, 0, 0).opsLines()));
        check("substitution equal to delete plus insert prefers diagonal", () -> {
            EditDistance ed = solver("ab", "cd", 1, 1, 2);
            assertEquals("4", ed.distance());
            assertEquals(List.of("1: replace a->c", "2: replace b->d"), ed.opsLines());
        });
        check("swapped pair with expensive substitution", () -> {
            EditDistance ed = solver("xy", "yx", 1, 1, 10);
            assertEquals("2", ed.distance());
            assertEquals(List.of("source: - x y", "symbol: > | <", "target: y x -"), ed.align());
        });
    }

    // -- state and counters -------------------------------------------------

    private static void stateAndCounterChecks() {
        check("set without argument empties sequence", () -> {
            EditDistance ed = solver("abc", "def");
            ed.setA(null);
            ed.setB(null);
            assertEquals(0, ed.lenA());
            assertEquals(0, ed.lenB());
            assertEquals(List.of("A:", "B:", "costs: 1 1 1"), ed.dumpLines());
        });
        check("clearA and clearB touch one sequence", () -> {
            EditDistance ed = solver("abc", "def", 2, 3, 4);
            ed.distance();
            ed.clearA();
            assertEquals(0, ed.lenA());
            assertEquals(3, ed.lenB());
            assertEquals(12L, ed.lastDistance());
            ed.clearB();
            assertEquals(0, ed.lenB());
            assertEquals(List.of("A:", "B:", "costs: 2 3 4"), ed.dumpLines());
        });
        check("clear resets state but keeps counters", () -> {
            EditDistance ed = solver("kitten", "sitting", 2, 3, 4);
            ed.distance();
            ed.clear();
            assertEquals(0, ed.lenA());
            assertEquals(0, ed.lenB());
            assertEquals(List.of("A:", "B:", "costs: 1 1 1"), ed.dumpLines());
            assertEquals(null, ed.lastDistance());
            assertEquals(1L, ed.runs());
            assertEquals(56L, ed.dpCells());
            assertEquals(42L, ed.comparisons());
            assertEquals(4L, ed.matches());
            assertEquals(2L, ed.substitutions());
            assertEquals(0L, ed.deletions());
            assertEquals(1L, ed.insertions());
        });
        check("last distance survives state changes", () -> {
            EditDistance ed = solver("a", "b");
            ed.distance();
            ed.setA("xyz");
            ed.setB(null);
            ed.setCosts(5, 5, 5);
            assertEquals(1L, ed.lastDistance());
            assertEquals("15", ed.distance());
            assertEquals(15L, ed.lastDistance());
        });
        check("kitten counters after distance", () -> {
            EditDistance ed = solver("kitten", "sitting");
            ed.distance();
            assertEquals(1L, ed.runs());
            assertEquals(56L, ed.dpCells());
            assertEquals(42L, ed.comparisons());
            assertEquals(4L, ed.matches());
            assertEquals(2L, ed.substitutions());
            assertEquals(0L, ed.deletions());
            assertEquals(1L, ed.insertions());
        });
        check("all four DP commands count as runs", () -> {
            EditDistance ed = solver("kitten", "sitting", 2, 3, 4);
            ed.distance();
            ed.align();
            ed.opsLines();
            ed.table();
            assertEquals(4L, ed.runs());
            assertEquals(4L * 56L, ed.dpCells());
            assertEquals(4L * 42L, ed.comparisons());
            assertEquals(16L, ed.matches());
            assertEquals(8L, ed.substitutions());
            assertEquals(0L, ed.deletions());
            assertEquals(4L, ed.insertions());
            assertEquals(10L, ed.lastDistance());
        });
        check("empty sequence counters", () -> {
            EditDistance ed = solver("", "abc");
            ed.distance();
            assertEquals(1L, ed.runs());
            assertEquals(4L, ed.dpCells());
            assertEquals(0L, ed.comparisons());
            assertEquals(3L, ed.insertions());
            assertEquals(0L, ed.matches());
        });
        check("no counters after printed table limit failure", () -> {
            EditDistance ed = solver("a".repeat(199), "b".repeat(10));
            assertEditError(ed::table,
                    "table output is limited to 2000 cells (this table needs 2200).");
            assertEquals(0L, ed.runs());
            assertEquals(0L, ed.dpCells());
            assertEquals(0L, ed.comparisons());
            assertEquals(null, ed.lastDistance());
        });
        check("no counters after cell cap failure", () -> {
            EditDistance ed = solver("a".repeat(2000), "b".repeat(2000));
            assertEditError(ed::distance,
                    "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.");
            assertEquals(0L, ed.runs());
            assertEquals(0L, ed.dpCells());
            assertEquals(0L, ed.comparisons());
            assertEquals(null, ed.lastDistance());
        });
    }

    // -- limits -------------------------------------------------------------

    private static void limitChecks() {
        check("cell cap message", () ->
                assertEditError(() -> solver("a".repeat(2000), "b".repeat(2000)).distance(),
                        "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit."));
        check("cell cap over by one", () ->
                assertEditError(() -> solver("", "b".repeat(4000000)).distance(),
                        "DP table needs 1 x 4000001 = 4000001 cells, exceeding the 4000000-cell limit."));
        check("cell cap check boundary", () -> {
            EditDistance.checkCellCap(1, 4000000, 4000000L);
            try {
                EditDistance.checkCellCap(1, 4000001, 4000001L);
                throw new AssertionError("expected EditException");
            } catch (EditException e) {
                assertEquals("DP table needs 1 x 4000001 = 4000001 cells, exceeding the "
                        + "4000000-cell limit.", e.getMessage());
            }
        });
        check("table printed limit message", () ->
                assertEditError(() -> solver("a".repeat(199), "b".repeat(10)).table(),
                        "table output is limited to 2000 cells (this table needs 2200)."));
        check("table printed limit exact boundary allowed", () -> {
            EditDistance ed = solver("a".repeat(199), "b".repeat(9));
            List<String> rows = ed.table();
            assertEquals(200, rows.size());
            assertEquals(1L, ed.runs());
            assertEquals(2000L, ed.dpCells());
        });
        check("table cell cap checked before printed limit", () ->
                assertEditError(() -> solver("a".repeat(2000), "b".repeat(2000)).table(),
                        "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit."));
        check("cell cap exact boundary allowed", () -> {
            EditDistance ed = solver("a".repeat(1999), "b".repeat(1999));
            assertEquals("1999", ed.distance());
            assertEquals(1L, ed.runs());
            assertEquals(4000000L, ed.dpCells());
            assertEquals(1999L * 1999L, ed.comparisons());
            assertEquals(1999L, ed.substitutions());
        });
    }

    // -- randomized ---------------------------------------------------------

    private static void randomizedChecks() {
        check("random instances against reference", () -> {
            Random random = new Random(20261229L);
            String[] alphabets = {"ab", "abc", "a가👋", "ab\ue000\u0000"};
            long[] costOptions = {0, 1, 2, 3, 5};
            for (int round = 0; round < 70; round++) {
                String alphabet = alphabets[random.nextInt(alphabets.length)];
                String a = randomString(random, alphabet, random.nextInt(7));
                String b = randomString(random, alphabet, random.nextInt(7));
                long ins = costOptions[random.nextInt(costOptions.length)];
                long dele = costOptions[random.nextInt(costOptions.length)];
                long sub = costOptions[random.nextInt(costOptions.length)];
                long expected = reference(a, b, ins, dele, sub);
                EditDistance ed = solver(a, b, ins, dele, sub);
                assertEquals(Long.toString(expected), ed.distance());
                assertEquals(Long.valueOf(expected), ed.lastDistance());
                verifyAlignment(a, b, ins, dele, sub, expected);
            }
        });
        check("random alignment rows match script", () -> {
            Random random = new Random(77L);
            for (int round = 0; round < 30; round++) {
                String a = randomString(random, "ab가", random.nextInt(6));
                String b = randomString(random, "ab가", random.nextInt(6));
                EditDistance ed = solver(a, b);
                List<String> rows = ed.align();
                List<String> source = rowTokens(rows.get(0));
                List<String> symbol = rowTokens(rows.get(1));
                List<String> target = rowTokens(rows.get(2));
                List<String> ops = solver(a, b).opsLines();
                assertEquals(source.size(), ops.size());
                assertEquals(symbol.size(), ops.size());
                assertEquals(target.size(), ops.size());
                for (int index = 0; index < ops.size(); index++) {
                    assertTrue(ops.get(index).startsWith((index + 1) + ": "), "ops numbering");
                    String s = source.get(index);
                    String k = symbol.get(index);
                    String t = target.get(index);
                    switch (k) {
                        case "|" -> assertEquals(s, t);
                        case "*" -> assertFalse(s.equals(t), "replace differs");
                        case "<" -> assertEquals("-", t);
                        case ">" -> assertEquals("-", s);
                        default -> throw new AssertionError("bad symbol " + k);
                    }
                }
            }
        });
    }

    private static String randomString(Random random, String alphabet, int length) {
        int[] points = alphabet.codePoints().toArray();
        StringBuilder out = new StringBuilder();
        for (int index = 0; index < length; index++) {
            out.appendCodePoint(points[random.nextInt(points.length)]);
        }
        return out.toString();
    }

    // -- source decoding ----------------------------------------------------

    private static void sourceChecks() {
        check("decode ascii", () -> assertEquals("setA ab\n",
                SourceReader.decode("setA ab\n".getBytes(StandardCharsets.UTF_8), "x")));
        check("decode korean and emoji", () -> {
            String text = "setA 안녕👋\nsetB \ue000x\n";
            assertEquals(text, SourceReader.decode(text.getBytes(StandardCharsets.UTF_8), "x"));
        });
        check("one leading BOM dropped", () -> {
            byte[] data = concat(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF},
                    "setA a\n".getBytes(StandardCharsets.UTF_8));
            assertEquals("setA a\n", SourceReader.decode(data, "x"));
        });
        check("second BOM is kept", () -> {
            byte[] data = concat(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                    (byte) 0xEF, (byte) 0xBB, (byte) 0xBF}, "setA a\n".getBytes(
                            StandardCharsets.UTF_8));
            assertEquals("\ufeffsetA a\n", SourceReader.decode(data, "x"));
        });
        check("bom only", () -> assertEquals("", SourceReader.decode(
                new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF}, "x")));
        check("invalid byte offset", () -> {
            try {
                SourceReader.decode(new byte[] {'o', 'k', '\n', (byte) 0xFF}, "s.edit");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s.edit' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });
        check("invalid after korean", () -> {
            byte[] korean = "가".getBytes(StandardCharsets.UTF_8);
            byte[] data = concat(korean, new byte[] {(byte) 0xEA, (byte) 0xB0});
            try {
                SourceReader.decode(data, "<stdin>");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'<stdin>' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });
        check("overlong and surrogate rejected", () -> {
            byte[][] bad = {{(byte) 0xC0, (byte) 0x80}, {(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                    {(byte) 0xF4, (byte) 0x90, (byte) 0x80, (byte) 0x80}};
            for (byte[] data : bad) {
                try {
                    SourceReader.decode(data, "x");
                    throw new AssertionError("expected InputException");
                } catch (InputException expected) {
                    // ok
                }
            }
        });
        check("NUL byte is valid UTF-8", () -> assertEquals("setA a\u0000b\n",
                SourceReader.decode(new byte[] {'s', 'e', 't', 'A', ' ', 'a', 0, 'b', '\n'},
                        "x")));
        check("split lines empty", () -> assertEquals(List.of(), SourceReader.splitLines("")));
        check("split lines lf", () ->
                assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb\n")));
        check("split lines no trailing newline", () ->
                assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb")));
        check("split lines crlf", () ->
                assertEquals(List.of("a", "b"), SourceReader.splitLines("a\r\nb\r\n")));
        check("split lines bare cr", () ->
                assertEquals(List.of("a", "b"), SourceReader.splitLines("a\rb\r")));
        check("split lines mixed", () ->
                assertEquals(List.of("a", "b", "c", "d"), SourceReader.splitLines("a\r\nb\rc\nd")));
        check("split lines blank kept", () ->
                assertEquals(List.of("a", "", "", "b"), SourceReader.splitLines("a\n\n\r\nb\n")));
    }

    private static byte[] concat(byte[] first, byte[] second) {
        byte[] out = Arrays.copyOf(first, first.length + second.length);
        System.arraycopy(second, 0, out, first.length, second.length);
        return out;
    }

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("blank and comment lines", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   \t  ", 1));
            assertEquals(null, ScriptParser.parseLine("# comment", 1));
            assertEquals(null, ScriptParser.parseLine("   \t# indented comment", 1));
        });
        check("hash is literal inside a token", () -> {
            assertEquals(null, ScriptParser.parseLine("#setA x", 1));
            Op op = ScriptParser.parseLine("setA #tag", 2);
            assertEquals(List.of("#tag"), op.args());
            assertScriptError(() -> ScriptParser.parseLine("setA #tag extra", 2), 2, 11,
                    "unexpected argument 'extra'.");
        });
        check("setA with token", () -> {
            Op op = ScriptParser.parseLine("setA kitten", 3);
            assertEquals("setA", op.kind());
            assertEquals(3, op.line());
            assertEquals(1, op.column());
            assertEquals(List.of("kitten"), op.args());
        });
        check("setA without argument is empty", () -> {
            Op op = ScriptParser.parseLine("  setA", 1);
            assertEquals("setA", op.kind());
            assertEquals(3, op.column());
            assertEquals(List.of(), op.args());
            assertEquals(List.of(), ScriptParser.parseLine("setA   \t", 1).args());
        });
        check("setB with unicode token", () ->
                assertEquals(List.of("안녕👋"), ScriptParser.parseLine("setB 안녕👋", 1).args()));
        check("setA extra argument column in code points", () ->
                assertScriptError(() -> ScriptParser.parseLine("setA 안녕 extra", 4), 4, 9,
                        "unexpected argument 'extra'."));
        check("clearA and clearB", () -> {
            Op a = ScriptParser.parseLine("clearA", 1);
            Op b = ScriptParser.parseLine("clearB", 1);
            assertEquals("clearA", a.kind());
            assertEquals(1, a.column());
            assertEquals("clearB", b.kind());
            assertEquals(List.of(), b.args());
        });
        check("zero argument commands", () -> {
            for (String command : List.of("distance", "align", "ops", "table", "dump", "clear")) {
                Op op = ScriptParser.parseLine("  " + command, 2);
                assertEquals(command, op.kind());
                assertEquals(2, op.line());
                assertEquals(3, op.column());
            }
        });
        check("costs parsed", () -> {
            Op op = ScriptParser.parseLine("costs 2 3 4", 1);
            assertEquals("costs", op.kind());
            assertEquals(2L, op.ins());
            assertEquals(3L, op.dele());
            assertEquals(4L, op.sub());
        });
        check("costs leading zeros and max", () -> {
            Op op = ScriptParser.parseLine("costs 000 0002 1000000000", 1);
            assertEquals(0L, op.ins());
            assertEquals(2L, op.dele());
            assertEquals(1000000000L, op.sub());
        });
        check("costs invalid first token", () ->
                assertScriptError(() -> ScriptParser.parseLine("costs x 1 1", 1), 1, 7,
                        "invalid cost 'x': expected a non-negative integer."));
        check("costs invalid second token column", () ->
                assertScriptError(() -> ScriptParser.parseLine("costs 1 -2 1", 1), 1, 9,
                        "invalid cost '-2': expected a non-negative integer."));
        check("costs exceeds third token", () ->
                assertScriptError(() -> ScriptParser.parseLine("costs 1 2 1000000001", 1), 1, 11,
                        "invalid cost '1000000001': exceeds 1000000000."));
        check("costs missing arguments", () -> {
            for (String text : List.of("costs", "costs 1", "costs 1 2", "costs   ")) {
                assertScriptError(() -> ScriptParser.parseLine(text, 5), 5, 6,
                        "costs requires 3 arguments.");
            }
        });
        check("costs extra argument", () ->
                assertScriptError(() -> ScriptParser.parseLine("costs 1 2 3 4", 1), 1, 13,
                        "unexpected argument '4'."));
        check("zero argument commands reject arguments", () -> {
            for (String command : List.of("distance", "align", "ops", "table", "dump", "clear",
                    "clearA")) {
                assertScriptError(() -> ScriptParser.parseLine(command + " now", 2), 2,
                        command.length() + 2, "unexpected argument 'now'.");
            }
        });
        check("unknown command", () ->
                assertScriptError(() -> ScriptParser.parseLine("  frobnicate x", 3), 3, 3,
                        "unknown command 'frobnicate'."));
        check("unknown unicode command", () ->
                assertScriptError(() -> ScriptParser.parseLine("설정 a", 1), 1, 1,
                        "unknown command '설정'."));
        check("tabs separate tokens", () ->
                assertEquals(List.of("abc"), ScriptParser.parseLine("setA\t\tabc\t", 1).args()));
        check("tokens may hold punctuation", () -> {
            for (String token : List.of("\"\"", "a->b", "-", "a:b", "[]", "{x}", "a=b")) {
                assertEquals(List.of(token), ScriptParser.parseLine("setA " + token, 1).args());
            }
        });
        check("NUL inside token", () ->
                assertEquals(List.of("a\u0000b"), ScriptParser.parseLine("setA a\u0000b", 1).args()));
        check("parse skips blank and comment lines", () -> {
            List<Op> ops = parse("# c\n\n  \nsetA a\n\t# d\ndistance");
            assertEquals(2, ops.size());
            assertEquals("setA", ops.get(0).kind());
            assertEquals("distance", ops.get(1).kind());
        });
        check("parse stops at first error", () ->
                assertScriptError(() -> parse("setA a\nbogus\ndistance"), 2, 1,
                        "unknown command 'bogus'."));
        check("parse empty source", () -> assertEquals(List.of(), parse("")));
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("kitten script output", () -> {
            RunResult result = runScript("setA kitten\nsetB sitting\ndistance\nalign\nops\n");
            assertEquals("3\n"
                    + "source: k i t t e n -\n"
                    + "symbol: * | | | * | >\n"
                    + "target: s i t t i n g\n"
                    + "1: replace k->s\n"
                    + "2: keep i\n"
                    + "3: keep t\n"
                    + "4: keep t\n"
                    + "5: replace e->i\n"
                    + "6: keep n\n"
                    + "7: insert g\n", result.output());
            assertEquals(5L, result.operations());
            assertEquals(3L, result.runs());
            assertEquals(3L * 56L, result.dpCells());
            assertEquals(3L * 42L, result.comparisons());
            assertEquals(12L, result.matches());
            assertEquals(6L, result.substitutions());
            assertEquals(3L, result.insertions());
            assertEquals(0L, result.deletions());
            assertEquals(3L, result.lastDistance());
            assertEquals(6, result.lenA());
            assertEquals(7, result.lenB());
        });
        check("default result fields", () -> {
            RunResult result = runScript("");
            assertEquals(0L, result.operations());
            assertEquals(0L, result.runs());
            assertEquals(0L, result.dpCells());
            assertEquals(0L, result.comparisons());
            assertEquals(0L, result.matches());
            assertEquals(0L, result.substitutions());
            assertEquals(0L, result.deletions());
            assertEquals(0L, result.insertions());
            assertEquals(null, result.lastDistance());
            assertEquals(0, result.lenA());
            assertEquals(0, result.lenB());
            assertEquals("", result.output());
        });
        check("set without argument empties via engine", () -> {
            RunResult result = runScript("setA abc\nsetA\nsetB def\nclearB\ndump\n");
            assertEquals("A:\nB:\ncosts: 1 1 1\n", result.output());
            assertEquals(0, result.lenA());
            assertEquals(0, result.lenB());
        });
        check("clearA and clearB via engine", () ->
                assertEquals("A:\nB: d e f\ncosts: 1 1 1\n"
                        + "A:\nB:\ncosts: 1 1 1\n",
                        runScript("setA abc\nsetB def\nclearA\ndump\nclearB\ndump\n").output()));
        check("costs used by engine", () -> {
            RunResult result = runScript("setA kitten\nsetB sitting\ncosts 2 3 4\ndistance\ndump\n");
            assertEquals("10\nA: k i t t e n\nB: s i t t i n g\ncosts: 2 3 4\n", result.output());
            assertEquals(10L, result.lastDistance());
        });
        check("clear resets state but keeps counters via engine", () -> {
            RunResult result = runScript("setA ab\nsetB b\ncosts 2 3 4\ndistance\nclear\ndump\n"
                    + "distance\n");
            assertEquals("3\nA:\nB:\ncosts: 1 1 1\n0\n", result.output());
            assertEquals(7L, result.operations());
            assertEquals(2L, result.runs());
            assertEquals(7L, result.dpCells());
            assertEquals(2L, result.comparisons());
            assertEquals(0L, result.lastDistance());
        });
        check("table command via engine", () -> {
            RunResult result = runScript("setA ab\nsetB b\ntable\n");
            assertEquals("0: 0 1\n1(a): 1 1\n2(b): 2 1\n", result.output());
            assertEquals(1L, result.runs());
            assertEquals(1L, result.lastDistance());
        });
        check("comments are not operations", () -> {
            RunResult result = runScript("# comment\n\n  setA a\n\t# another\ndistance\n");
            assertEquals("1\n", result.output());
            assertEquals(2L, result.operations());
        });
        check("runtime error carries command position", () -> {
            String script = "# hi\nsetA " + "a".repeat(2000) + "\nsetB " + "b".repeat(2000)
                    + "\n  distance\n";
            assertScriptError(() -> runScript(script), 4, 3,
                    "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.");
        });
        check("table limit error carries command position", () ->
                assertScriptError(() -> runScript("setA " + "a".repeat(199) + "\nsetB "
                        + "b".repeat(10) + "\ntable"), 3, 1,
                        "table output is limited to 2000 cells (this table needs 2200)."));
        check("unicode script via engine", () -> {
            RunResult result = runScript("setA 안녕👋\nsetB 안녕-\ndistance\nops\ndump\n");
            assertEquals("1\n1: keep 안\n2: keep 녕\n3: replace 👋->-\n"
                    + "A: 안 녕 👋\nB: 안 녕 -\ncosts: 1 1 1\n", result.output());
            assertEquals(3, result.lenA());
            assertEquals(3, result.lenB());
        });
        check("NUL code point via engine", () ->
                assertEquals("1\n", runScript("setA a\u0000b\nsetB a\u0000c\ndistance\n").output()));
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("empty stats exact", () -> {
            RunResult empty = new RunResult(0, 0, 0, 0, 0, 0, 0, 0, null, 0, 0, "");
            assertEquals("operations            0\n"
                    + "runs                  0\n"
                    + "dpCells               0\n"
                    + "comparisons           0\n"
                    + "matches               0\n"
                    + "substitutions         0\n"
                    + "deletions             0\n"
                    + "insertions            0\n"
                    + "lastDistance          -\n"
                    + "lenA                  0\n"
                    + "lenB                  0\n", Report.renderStats(empty));
        });
        check("stats after run exact", () ->
                assertEquals("operations            3\n"
                        + "runs                  1\n"
                        + "dpCells               56\n"
                        + "comparisons           42\n"
                        + "matches               4\n"
                        + "substitutions         2\n"
                        + "deletions             0\n"
                        + "insertions            1\n"
                        + "lastDistance          3\n"
                        + "lenA                  6\n"
                        + "lenB                  7\n",
                        Report.renderStats(runScript("setA kitten\nsetB sitting\ndistance\n"))));
        check("every stats row is padded to 20 columns", () -> {
            String stats = Report.renderStats(runScript("setA ab\nsetB a\ndistance\n"));
            String[] lines = stats.split("\n", -1);
            assertEquals(12, lines.length);
            for (int index = 0; index < 11; index++) {
                assertEquals(20, lines[index].substring(0, 20).length());
                assertEquals("  ", lines[index].substring(20, 22));
                assertTrue(lines[index].substring(22).length() > 0, "value present");
                assertEquals(lines[index].substring(0, 20).stripTrailing(),
                        lines[index].substring(0, 20).strip());
            }
        });
        check("stats large values", () -> {
            String stats = Report.renderStats(runScript("setA abc\nsetB \ncosts 1 1000000000 1\n"
                    + "distance\n"));
            assertTrue(stats.contains("lastDistance          3000000000\n"), "large lastDistance");
        });
    }

    private static void jsonChecks() {
        check("empty json exact", () -> {
            RunResult empty = new RunResult(0, 0, 0, 0, 0, 0, 0, 0, null, 0, 0, "");
            assertEquals("{\n"
                    + "  \"operations\": 0,\n"
                    + "  \"runs\": 0,\n"
                    + "  \"dpCells\": 0,\n"
                    + "  \"comparisons\": 0,\n"
                    + "  \"matches\": 0,\n"
                    + "  \"substitutions\": 0,\n"
                    + "  \"deletions\": 0,\n"
                    + "  \"insertions\": 0,\n"
                    + "  \"lastDistance\": null,\n"
                    + "  \"lenA\": 0,\n"
                    + "  \"lenB\": 0\n"
                    + "}\n", Report.renderJson(empty));
        });
        check("json after run exact", () ->
                assertEquals("{\n"
                        + "  \"operations\": 3,\n"
                        + "  \"runs\": 1,\n"
                        + "  \"dpCells\": 56,\n"
                        + "  \"comparisons\": 42,\n"
                        + "  \"matches\": 4,\n"
                        + "  \"substitutions\": 2,\n"
                        + "  \"deletions\": 0,\n"
                        + "  \"insertions\": 1,\n"
                        + "  \"lastDistance\": 3,\n"
                        + "  \"lenA\": 6,\n"
                        + "  \"lenB\": 7\n"
                        + "}\n",
                        Report.renderJson(runScript("setA kitten\nsetB sitting\ndistance\n"))));
        check("json after clear has null lastDistance", () -> {
            String json = Report.renderJson(runScript("setA ab\nsetB a\ndistance\nclear\n"));
            assertTrue(json.contains("  \"lastDistance\": null,\n"), "null lastDistance");
            assertTrue(json.contains("  \"runs\": 1,\n"), "runs kept");
        });
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse args defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "asJson");
            assertFalse(options.asStats(), "asStats");
            assertFalse(options.wantHelp(), "wantHelp");
        });
        check("parse args json and stats flags", () -> {
            assertTrue(Cli.parseArgs(new String[] {"--json"}).asJson(), "json");
            assertTrue(Cli.parseArgs(new String[] {"--stats"}).asStats(), "stats");
        });
        check("parse args after file and double dash", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.edit", "--stats"});
            assertEquals("script.edit", options.file());
            assertTrue(options.asStats(), "stats");
            Cli.Options literal = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", literal.file());
            assertFalse(literal.asStats(), "no stats after --");
        });
        check("parse args dash means stdin", () ->
                assertEquals("-", Cli.parseArgs(new String[] {"-"}).file()));
        check("parse args help skips file count", () ->
                assertTrue(Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp(), "help"));
        check("parse args unknown option raises even with help", () -> {
            try {
                Cli.parseArgs(new String[] {"--help", "--bogus"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '--bogus'.", e.getMessage());
            }
        });
        check("parse args unknown short option", () -> {
            try {
                Cli.parseArgs(new String[] {"-v"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '-v'.", e.getMessage());
            }
        });
        check("parse args too many files", () -> {
            try {
                Cli.parseArgs(new String[] {"a.edit", "b.edit"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("expected at most one input file, got 2.", e.getMessage());
            }
        });
        check("parse args json and stats conflict", () -> {
            try {
                Cli.parseArgs(new String[] {"--json", "--stats"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("options '--json' and '--stats' cannot be used together.",
                        e.getMessage());
            }
        });
        check("cli help", () -> {
            CliResult result = cli("--help");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });
        check("cli short help", () -> {
            CliResult result = cli("-h");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
        });
        check("cli usage error", () -> {
            CliResult result = cli("--nope");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'editops --help' for more information.\n", result.err());
        });
        check("cli json stats conflict", () -> {
            CliResult result = cli("--json", "--stats");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("cannot be used together"), "conflict message");
        });
    }

    private static void cliRunChecks() {
        check("cli stdin script", () -> {
            CliResult result = cliScript("setA kitten\nsetB sitting\ndistance\nalign\nops\ndump\n");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("3\n"
                    + "source: k i t t e n -\n"
                    + "symbol: * | | | * | >\n"
                    + "target: s i t t i n g\n"
                    + "1: replace k->s\n"
                    + "2: keep i\n"
                    + "3: keep t\n"
                    + "4: keep t\n"
                    + "5: replace e->i\n"
                    + "6: keep n\n"
                    + "7: insert g\n"
                    + "A: k i t t e n\n"
                    + "B: s i t t i n g\n"
                    + "costs: 1 1 1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli stdin with dash", () -> {
            CliResult result = cli(new String[] {"-"}, "setA a\nsetB b\ndistance\n".getBytes(
                    StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli file input", () -> {
            Path path = write("script.edit", "setA ab\nsetB ba\ndistance\ntable\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("2\n0: 0 1 2\n1(a): 1 1 1\n2(b): 2 1 2\n", result.out());
            assertEquals("", result.err());
        });
        check("cli stats and json from file", () -> {
            Path path = write("stats.edit", "setA kitten\nsetB sitting\ndistance\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult stats = cli("--stats", path.toString());
            assertEquals(Cli.EXIT_OK, stats.status());
            assertEquals("", stats.err());
            assertTrue(stats.out().contains("lastDistance          3\n"), "lastDistance");
            assertTrue(stats.out().contains("lenA                  6\n"), "lenA");
            assertTrue(stats.out().contains("lenB                  7\n"), "lenB");
            CliResult json = cli(path.toString(), "--json");
            assertEquals(Cli.EXIT_OK, json.status());
            assertTrue(json.out().contains("  \"lastDistance\": 3,\n"), "json lastDistance");
            assertTrue(json.out().contains("  \"runs\": 1,\n"), "json runs");
            assertTrue(json.out().contains("  \"lenB\": 7\n"), "json lenB");
        });
        check("cli syntax error message", () -> {
            CliResult result = cliScript("setA a\nfrobnicate\n");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'frobnicate'.\n",
                    result.err());
        });
        check("cli runtime error prints no partial output", () -> {
            String script = "setA a\nsetB b\ndistance\nsetA " + "a".repeat(2000) + "\nsetB "
                    + "b".repeat(2000) + "\ndistance\n";
            CliResult result = cliScript(script);
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 6, column 1: DP table needs 2001 x 2001 = "
                    + "4004001 cells, exceeding the 4000000-cell limit.\n", result.err());
        });
        check("cli table limit prints no partial output", () -> {
            String script = "setA " + "a".repeat(199) + "\nsetB " + "b".repeat(10) + "\ntable\n";
            CliResult result = cliScript(script);
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 1: table output is limited to 2000 "
                    + "cells (this table needs 2200).\n", result.err());
        });
        check("cli syntax error wins over earlier runtime error", () -> {
            String script = "setA " + "a".repeat(2000) + "\nsetB " + "b".repeat(2000)
                    + "\ndistance\ncosts 1 2\n";
            CliResult result = cliScript(script);
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 4, column 6: costs requires 3 arguments.\n",
                    result.err());
        });
        check("cli BOM and CRLF", () -> {
            byte[] data = concat(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF},
                    "setA ab\r\nsetB a\r\ndistance\r\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(new String[0], data);
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli bare CR", () -> {
            CliResult result = cli(new String[0], "setA ab\rsetB a\rdistance\r".getBytes(
                    StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli korean sequence output", () -> {
            CliResult result = cliScript("setA 안녕👋\nsetB 안녕-\ndistance\n");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli NUL in sequence preserved", () -> {
            byte[] script = {'s', 'e', 't', 'A', ' ', 'a', 0, 'b', '\n', 's', 'e', 't', 'B', ' ',
                'a', 0, 'c', '\n', 'd', 'i', 's', 't', 'a', 'n', 'c', 'e', '\n'};
            CliResult result = cli(new String[0], script);
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli blank and comment only script", () -> {
            CliResult result = cliScript("# only a comment\n\n   \n");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
        check("cli double dash file", () -> {
            Path path = write("--stats", "setA ab\nsetB a\ndistance\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult result = cli("--", path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli error message names the file", () -> {
            Path path = write("bad.edit", "setA ab\ndistance extra\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: " + path + ": line 2, column 10: unexpected argument 'extra'.\n",
                    result.err());
        });
    }

    private static void cliInputChecks() {
        check("cli invalid UTF-8 exits three", () -> {
            byte[] data = {'s', 'e', 't', 'A', ' ', 'a', 'b', '\n', (byte) 0xFF, '\n'};
            CliResult result = cli(new String[0], data);
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 8).\n", result.err());
        });
        check("cli invalid UTF-8 file exits three", () -> {
            byte[] data = {'s', 'e', 't', 'A', ' ', 'a', 'b', '\n', (byte) 0xFF, '\n'};
            Path path = write("bad-utf8.edit", data);
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 8).\n",
                    result.err());
        });
        check("cli missing file exits three", () -> {
            CliResult result = cli("no-such-file.edit");
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: cannot read 'no-such-file.edit': No such file or directory\n",
                    result.err());
        });
        check("cli directory exits three", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    "directory error message");
        });
    }

    private static void reportResults() {
        System.out.println(passed + " checks passed");
        if (!failures.isEmpty()) {
            System.out.println(failures.size() + " checks failed:");
            for (String failure : failures) {
                System.out.println("  FAIL: " + failure);
            }
            System.exit(1);
        }
    }
}
