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
 * Day 16 — tests for the item catalog, the full bottom-up 2-D DP table,
 * reconstruction and tie-break, limits and overflow, source decoding, script
 * parsing, the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out KnapOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class KnapOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private KnapOpsTest() {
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
        tempDir = Files.createTempDirectory("knapops-test-");
        catalogChecks();
        solveChecks();
        tableChecks();
        overflowAndLimitChecks();
        randomizedChecks();
        stressChecks();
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

    private static void assertKnapError(Check body, String expectedMessage) {
        try {
            body.run();
        } catch (KnapException e) {
            if (!expectedMessage.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected KnapException but got " + thrown);
        }
        throw new AssertionError("expected KnapException to be thrown");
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

    private static Path write(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path;
    }

    // -- independent brute-force reference -----------------------------------

    private static long bruteBest(List<Knapsack.Item> items, int count, int capacity) {
        long best = 0;
        for (long mask = 0; mask < (1L << count); mask++) {
            long weight = 0;
            long value = 0;
            for (int index = 0; index < count; index++) {
                if ((mask & (1L << index)) != 0) {
                    weight += items.get(index).weight();
                    value += items.get(index).value();
                }
            }
            if (weight <= capacity && value > best) {
                best = value;
            }
        }
        return best;
    }

    private static List<String> brutePreferSkipNames(List<Knapsack.Item> items, int capacity) {
        int count = items.size();
        int remaining = capacity;
        long value = bruteBest(items, count, capacity);
        List<String> reversed = new ArrayList<>();
        int i = count;
        while (i > 0) {
            if (bruteBest(items, i - 1, remaining) == value) {
                i--;
            } else {
                Knapsack.Item item = items.get(i - 1);
                reversed.add(item.name());
                remaining -= (int) item.weight();
                value -= item.value();
                i--;
            }
        }
        List<String> names = new ArrayList<>();
        for (int index = reversed.size() - 1; index >= 0; index--) {
            names.add(reversed.get(index));
        }
        return names;
    }

    // -- catalog --------------------------------------------------------------

    private static void catalogChecks() {
        check("empty catalog state", () -> {
            Knapsack knap = new Knapsack();
            assertEquals(0, knap.itemCount());
            assertTrue(knap.queryEmpty(), "empty");
            assertEquals("[]", knap.queryItems());
            assertEquals(0, knap.querySize());
            assertEquals(List.of(), knap.dumpLines());
            assertEquals(null, knap.lastCapacity());
            assertEquals(null, knap.lastValue());
            assertEquals(null, knap.lastWeight());
            assertEquals(null, knap.lastChosen());
        });

        check("add keeps code-point order", () -> {
            Knapsack knap = new Knapsack();
            knap.add("banana", 1, 2);
            knap.add("apple", 3, 4);
            knap.add("cherry", 5, 6);
            assertEquals(List.of("apple", "banana", "cherry"),
                    knap.items().stream().map(Knapsack.Item::name).toList());
            assertEquals("[apple(w=3, v=4), banana(w=1, v=2), cherry(w=5, v=6)]",
                    knap.queryItems());
            assertEquals(3L, knap.adds());
        });

        check("emoji sorts above private use", () -> {
            Knapsack knap = new Knapsack();
            knap.add("\uD83D\uDC4B", 1, 1); // U+1F44B as a surrogate pair
            knap.add("\uE000", 2, 2);
            knap.add("a", 3, 3);
            assertEquals(List.of("a", "\uE000", "\uD83D\uDC4B"),
                    knap.items().stream().map(Knapsack.Item::name).toList());
            assertEquals(List.of("1: a (w=3, v=3)", "2: \uE000 (w=2, v=2)",
                    "3: \uD83D\uDC4B (w=1, v=1)"), knap.dumpLines());
        });

        check("duplicate add is error", () -> {
            Knapsack knap = new Knapsack();
            knap.add("apple", 2, 3);
            assertKnapError(() -> knap.add("apple", 1, 1), "item 'apple' already exists.");
            assertEquals(1L, knap.adds());
            assertEquals(1, knap.itemCount());
        });

        check("remove item keeps order", () -> {
            Knapsack knap = new Knapsack();
            knap.add("apple", 2, 3);
            knap.add("banana", 3, 4);
            knap.add("cherry", 4, 5);
            knap.remove("banana");
            assertEquals(List.of("apple", "cherry"),
                    knap.items().stream().map(Knapsack.Item::name).toList());
            assertEquals(1L, knap.removes());
        });

        check("remove missing is error", () -> {
            Knapsack knap = new Knapsack();
            assertKnapError(() -> knap.remove("ghost"), "item 'ghost' does not exist.");
            assertEquals(0L, knap.removes());
        });

        check("clear keeps counters and resets last", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 2, 3);
            knap.add("b", 3, 4);
            knap.solve(4);
            knap.remove("b");
            knap.clear();
            assertEquals(0, knap.itemCount());
            assertEquals(null, knap.lastCapacity());
            assertEquals(null, knap.lastValue());
            assertEquals(null, knap.lastWeight());
            assertEquals(null, knap.lastChosen());
            assertEquals(2L, knap.adds());
            assertEquals(1L, knap.removes());
            assertEquals(1L, knap.solves());
        });

        check("format helpers", () -> {
            Knapsack knap = new Knapsack();
            knap.add("x", 0, 0);
            assertEquals("x(w=0, v=0)", Knapsack.formatItem(knap.items().get(0)));
            assertEquals("[]", Knapsack.formatNames(List.of()));
            assertEquals("[x, y]", Knapsack.formatNames(List.of("x", "y")));
        });

        check("korean names sort by code point", () -> {
            Knapsack knap = new Knapsack();
            knap.add("사과", 2, 5);
            knap.add("가", 1, 1);
            assertEquals("[가(w=1, v=1), 사과(w=2, v=5)]", knap.queryItems());
        });

        check("embedded NUL name", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a\u0000b", 1, 2);
            knap.add("a", 1, 1);
            assertEquals(List.of("a", "a\u0000b"),
                    knap.items().stream().map(Knapsack.Item::name).toList());
        });
    }

    // -- solve ----------------------------------------------------------------

    private static void solveChecks() {
        check("classic example capacity 5", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 2, 3);
            knap.add("b", 3, 4);
            knap.add("c", 4, 5);
            knap.add("d", 5, 8);
            assertEquals("[d] = 8 (weight=5/5)", knap.solve(5));
            assertEquals(5L, knap.lastCapacity());
            assertEquals(8L, knap.lastValue());
            assertEquals(5L, knap.lastWeight());
            assertEquals(List.of("d"), knap.lastChosen());
        });

        check("classic example tie keeps earlier items", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 2, 3);
            knap.add("b", 3, 4);
            knap.add("c", 4, 5);
            knap.add("d", 5, 8);
            assertEquals("[a, c] = 8 (weight=6/6)", knap.solve(6));
            assertEquals("[a, d] = 11 (weight=7/7)", knap.solve(7));
        });

        check("empty catalog solve", () -> {
            Knapsack knap = new Knapsack();
            assertEquals("[] = 0 (weight=0/0)", knap.solve(0));
            assertEquals("[] = 0 (weight=0/10)", knap.solve(10));
            assertEquals(List.of(), knap.lastChosen());
            assertEquals(10L, knap.lastCapacity());
            assertEquals(1L + 11L, knap.dpCells());
            assertEquals(0L, knap.transitions());
            assertEquals(0L, knap.comparisons());
        });

        check("zero capacity with zero-weight item", () -> {
            Knapsack knap = new Knapsack();
            knap.add("heavy", 1, 100);
            assertEquals("[] = 0 (weight=0/0)", knap.solve(0));
            knap.add("feather", 0, 7);
            assertEquals("[feather] = 7 (weight=0/0)", knap.solve(0));
        });

        check("zero-weight items taken always", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 0, 3);
            knap.add("b", 0, 4);
            knap.add("c", 0, 0);
            knap.add("d", 1, 100);
            assertEquals("[a, b, d] = 107 (weight=1/1)", knap.solve(1));
        });

        check("zero-value items skipped by tie-break", () -> {
            Knapsack knap = new Knapsack();
            knap.add("empty", 1, 0);
            knap.add("a", 1, 2);
            assertEquals("[a] = 2 (weight=1/1)", knap.solve(1));
            assertEquals("[a] = 2 (weight=1/2)", knap.solve(2));
        });

        check("prefer-skip tie-break keeps earlier item", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 2, 3);
            knap.add("b", 2, 3);
            assertEquals("[a] = 3 (weight=2/2)", knap.solve(2));
        });

        check("prefer-skip tie between single and pair", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 1, 2);
            knap.add("m", 2, 4);
            knap.add("z", 1, 2);
            assertEquals("[m] = 4 (weight=2/2)", knap.solve(2));
        });

        check("heavy item ignored", () -> {
            Knapsack knap = new Knapsack();
            knap.add("tiny", 1, 1);
            knap.add("huge", 1000, 9999);
            assertEquals("[tiny] = 1 (weight=1/5)", knap.solve(5));
        });

        check("unicode names in result", () -> {
            Knapsack knap = new Knapsack();
            knap.add("사과", 2, 5);
            knap.add("배", 3, 7);
            assertEquals("[배] = 7 (weight=3/3)", knap.solve(3));
            knap.add("\uD83D\uDC4B", 1, 1);
            assertEquals("[배, \uD83D\uDC4B] = 8 (weight=4/4)", knap.solve(4));
        });

        check("counters accumulate across solves", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 2, 3);
            knap.add("b", 1, 2);
            knap.solve(4);
            assertEquals(1L, knap.solves());
            assertEquals(15L, knap.dpCells());
            assertEquals(10L, knap.transitions());
            assertEquals(7L, knap.comparisons());
            knap.add("c", 10, 1);
            knap.solve(4);
            assertEquals(2L, knap.solves());
            assertEquals(15L + 20L, knap.dpCells());
            assertEquals(10L + 15L, knap.transitions());
            assertEquals(14L, knap.comparisons());
        });

        check("table counts as solve", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 2, 3);
            List<String> lines = knap.table(3);
            assertEquals(1L, knap.solves());
            assertEquals(3L, knap.lastCapacity());
            assertEquals(3L, knap.lastValue());
            assertEquals(2L, knap.lastWeight());
            assertEquals(List.of("a"), knap.lastChosen());
            assertEquals(List.of("0: 0 0 0 0", "1(a): 0 0 3 3"), lines);
        });
    }

    // -- table ----------------------------------------------------------------

    private static void tableChecks() {
        check("table rows format", () -> {
            Knapsack knap = new Knapsack();
            knap.add("apple", 2, 3);
            knap.add("banana", 3, 4);
            knap.add("cherry", 4, 5);
            assertEquals(List.of(
                    "0: 0 0 0 0 0",
                    "1(apple): 0 0 3 3 3",
                    "2(banana): 0 0 3 4 4",
                    "3(cherry): 0 0 3 4 5"), knap.table(4));
        });

        check("table empty catalog", () -> {
            Knapsack knap = new Knapsack();
            assertEquals(List.of("0: 0 0 0 0"), knap.table(3));
            assertEquals(List.of("0: 0"), knap.table(0));
        });

        check("table with zero-weight item", () -> {
            Knapsack knap = new Knapsack();
            knap.add("feather", 0, 7);
            knap.add("rock", 2, 5);
            assertEquals(List.of(
                    "0: 0 0 0 0",
                    "1(feather): 7 7 7 7",
                    "2(rock): 7 7 12 12"), knap.table(3));
        });

        check("table exact 2000-cell limit allowed", () -> {
            Knapsack knap = new Knapsack();
            for (int i = 0; i < 9; i++) {
                knap.add("i" + i, 1, 1);
            }
            List<String> lines = knap.table(199);
            assertEquals(10, lines.size());
            assertEquals(1L, knap.solves());
            assertEquals(9L, knap.lastValue());
        });

        check("table over 2000-cell limit rejected", () -> {
            Knapsack knap = new Knapsack();
            for (int i = 0; i < 10; i++) {
                knap.add("i" + i, 1, 1);
            }
            assertKnapError(() -> knap.table(182),
                    "table output is limited to 2000 cells (this table needs 2013).");
            assertEquals(0L, knap.solves());
        });

        check("table output limit checked before build", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 1, 1);
            assertKnapError(() -> knap.table(1000000),
                    "table output is limited to 2000 cells (this table needs 2000002).");
        });
    }

    // -- overflow and limits --------------------------------------------------

    private static void overflowAndLimitChecks() {
        check("value overflow reported", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 1, Knapsack.MAX_VALUE);
            knap.add("b", 1, 1);
            assertKnapError(() -> knap.solve(2), "value overflow on item 'b' at capacity 2.");
            assertEquals(0L, knap.solves());
            assertEquals(0L, knap.dpCells());
            assertEquals(0L, knap.transitions());
            assertEquals(0L, knap.comparisons());
        });

        check("value overflow exact boundary allowed", () -> {
            Knapsack knap = new Knapsack();
            knap.add("a", 1, Knapsack.MAX_VALUE - 1);
            knap.add("b", 1, 1);
            assertEquals("[a, b] = 9223372036854775807 (weight=2/2)", knap.solve(2));
        });

        check("cell cap exceeded message", () -> {
            Knapsack knap = new Knapsack();
            for (int i = 0; i < 4; i++) {
                knap.add("i" + i, 10, 1);
            }
            assertKnapError(() -> knap.solve(1000000),
                    "DP table needs 5 x 1000001 = 5000005 cells, exceeding the 4000000-cell limit.");
            assertEquals(0L, knap.solves());
        });

        check("cell cap exact boundary allowed", () -> {
            Knapsack knap = new Knapsack();
            for (int i = 0; i < 3; i++) {
                knap.add("i" + i, 10, 1);
            }
            assertEquals("[i0, i1, i2] = 3 (weight=30/999999)", knap.solve(999999));
            assertEquals(Knapsack.MAX_CELLS, knap.dpCells());
        });

        check("solver constants", () -> {
            assertEquals(9223372036854775807L, Knapsack.MAX_VALUE);
            assertEquals(1000000, Knapsack.MAX_CAPACITY);
            assertEquals(4000000L, Knapsack.MAX_CELLS);
            assertEquals(2000L, Knapsack.MAX_TABLE_CELLS);
        });
    }

    // -- randomized brute force ------------------------------------------------

    private static void randomizedChecks() {
        check("random instances match brute force", () -> {
            Random rng = new Random(20261228L);
            for (int caseIndex = 0; caseIndex < 60; caseIndex++) {
                int count = rng.nextInt(7);
                int capacity = rng.nextInt(13);
                Knapsack knap = new Knapsack();
                for (int index = 0; index < count; index++) {
                    knap.add("i" + index, rng.nextInt(6), rng.nextInt(9));
                }
                List<Knapsack.Item> items = knap.items();
                long expectedValue = bruteBest(items, count, capacity);
                List<String> expectedNames = brutePreferSkipNames(items, capacity);
                String line = knap.solve(capacity);
                String expectedLine = Knapsack.formatNames(expectedNames) + " = " + expectedValue
                        + " (weight=" + remainingAfter(items, expectedNames) + "/"
                        + capacity + ")";
                assertEquals(expectedLine, line);
                assertEquals(expectedValue, knap.lastValue());
                assertEquals(expectedNames, knap.lastChosen());
            }
        });

        check("random fill counters", () -> {
            Random rng = new Random(16016L);
            for (int caseIndex = 0; caseIndex < 30; caseIndex++) {
                int count = rng.nextInt(6);
                int capacity = rng.nextInt(10);
                Knapsack knap = new Knapsack();
                int[] weights = new int[count];
                for (int index = 0; index < count; index++) {
                    weights[index] = rng.nextInt(5);
                    knap.add("x" + index, weights[index], rng.nextInt(5));
                }
                knap.solve(capacity);
                assertEquals((long) (count + 1) * (capacity + 1), knap.dpCells());
                assertEquals((long) count * (capacity + 1), knap.transitions());
                long expectedComparisons = 0;
                for (int weight : weights) {
                    expectedComparisons += Math.max(0, capacity - weight + 1);
                }
                assertEquals(expectedComparisons, knap.comparisons());
            }
        });

        check("random tables match reference dp", () -> {
            Random rng = new Random(4242L);
            for (int caseIndex = 0; caseIndex < 25; caseIndex++) {
                int count = rng.nextInt(5);
                int capacity = rng.nextInt(8);
                Knapsack knap = new Knapsack();
                int[][] data = new int[count][2];
                for (int index = 0; index < count; index++) {
                    data[index][0] = rng.nextInt(5);
                    data[index][1] = rng.nextInt(9);
                    knap.add("i" + index, data[index][0], data[index][1]);
                }
                long[][] table = new long[count + 1][capacity + 1];
                for (int i = 1; i <= count; i++) {
                    int weight = data[i - 1][0];
                    int value = data[i - 1][1];
                    for (int c = 0; c <= capacity; c++) {
                        long skip = table[i - 1][c];
                        long take = weight <= c ? table[i - 1][c - weight] + value : -1;
                        table[i][c] = Math.max(skip, take);
                    }
                }
                List<String> lines = knap.table(capacity);
                for (int i = 0; i <= count; i++) {
                    StringBuilder expected = new StringBuilder();
                    expected.append(i == 0 ? "0: " : i + "(i" + (i - 1) + "): ");
                    for (int c = 0; c <= capacity; c++) {
                        if (c > 0) {
                            expected.append(' ');
                        }
                        expected.append(table[i][c]);
                    }
                    assertEquals(expected.toString(), lines.get(i));
                }
                assertEquals(table[count][capacity], knap.lastValue());
            }
        });
    }

    private static int remainingAfter(List<Knapsack.Item> items, List<String> chosenNames) {
        int weight = 0;
        for (Knapsack.Item item : items) {
            if (chosenNames.contains(item.name())) {
                weight += (int) item.weight();
            }
        }
        return weight;
    }

    // -- stress ---------------------------------------------------------------

    private static void stressChecks() {
        check("stress 40 items capacity 200", () -> {
            Knapsack knap = new Knapsack();
            for (int index = 0; index < 40; index++) {
                int weight = (index % 7) + 1;
                int value = (index % 5) + 2;
                knap.add(String.format("item%02d", index), weight, value);
            }
            // Verify against an independent 2-D reference computed in the test.
            List<Knapsack.Item> items = knap.items();
            int capacity = 200;
            long[][] table = new long[items.size() + 1][capacity + 1];
            for (int i = 1; i <= items.size(); i++) {
                long w = items.get(i - 1).weight();
                long v = items.get(i - 1).value();
                for (int c = 0; c <= capacity; c++) {
                    long skip = table[i - 1][c];
                    long take = w <= c ? table[i - 1][c - (int) w] + v : -1;
                    table[i][c] = Math.max(skip, take);
                }
            }
            long expected = table[items.size()][capacity];
            String line = knap.solve(capacity);
            assertTrue(line.contains("= " + expected + " (weight="), "value in " + line);
            assertTrue(line.contains("weight="), "weight in " + line);
            assertEquals((long) (items.size() + 1) * (capacity + 1), knap.dpCells());
        });

        check("stress 60 solves with removals", () -> {
            Knapsack knap = new Knapsack();
            for (int index = 0; index < 30; index++) {
                knap.add(String.format("k%02d", index), index % 9, index % 11);
            }
            long expectedCells = 0;
            for (int round = 0; round < 20; round++) {
                int capacity = 5 + round;
                knap.solve(capacity);
                expectedCells += (long) (knap.itemCount() + 1) * (capacity + 1);
                if (round % 2 == 0) {
                    knap.remove(String.format("k%02d", round));
                }
            }
            assertEquals(20L, knap.solves());
            assertEquals(expectedCells, knap.dpCells());
        });

        check("stress capacity 5000 with 10 items", () -> {
            Knapsack knap = new Knapsack();
            for (int index = 0; index < 10; index++) {
                knap.add("w" + index, (index + 1) * 100, (index + 1) * 7);
            }
            String line = knap.solve(5000);
            assertEquals("[w0, w1, w2, w3, w5, w6, w7, w8, w9] = 350 (weight=5000/5000)", line);
            assertEquals(5000L, knap.lastWeight());
            assertEquals(350L, knap.lastValue());
            assertEquals(11L * 5001L, knap.dpCells());
        });
    }

    // -- source ---------------------------------------------------------------

    private static void sourceChecks() {
        check("decode plain ascii", () -> {
            assertEquals("add a 1 2\n", SourceReader.decode("add a 1 2\n".getBytes(
                    StandardCharsets.UTF_8), "x"));
        });

        check("decode korean and emoji", () -> {
            String text = "add 안녕 1 2\nadd \uD83D\uDC4B 3 4\n";
            assertEquals(text, SourceReader.decode(text.getBytes(StandardCharsets.UTF_8), "x"));
        });

        check("decode drops one leading BOM", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a', '\n'};
            assertEquals("a\n", SourceReader.decode(data, "x"));
        });

        check("decode keeps second BOM", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, (byte) 0xEF,
                    (byte) 0xBB, (byte) 0xBF, 'a'};
            assertEquals("\uFEFFa", SourceReader.decode(data, "x"));
        });

        check("decode BOM only", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            assertEquals("", SourceReader.decode(data, "x"));
        });

        check("decode invalid byte offset", () -> {
            try {
                SourceReader.decode(new byte[] {'o', 'k', '\n', (byte) 0xFF}, "s.knap");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s.knap' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });

        check("decode invalid after korean", () -> {
            byte[] korean = "가".getBytes(StandardCharsets.UTF_8);
            byte[] data = Arrays.copyOf(korean, korean.length + 2);
            data[korean.length] = (byte) 0xEA;
            data[korean.length + 1] = (byte) 0xB0;
            try {
                SourceReader.decode(data, "<stdin>");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'<stdin>' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });

        check("decode overlong and surrogate rejected", () -> {
            byte[][] broken = {
                {(byte) 0xC0, (byte) 0x80},
                {(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                {(byte) 0xF4, (byte) 0x90, (byte) 0x80, (byte) 0x80}};
            for (byte[] data : broken) {
                try {
                    SourceReader.decode(data, "x");
                    throw new AssertionError("expected InputException");
                } catch (InputException expected) {
                    // expected
                }
            }
        });

        check("decode NUL byte is valid", () -> {
            byte[] data = {'a', 0, 'b'};
            assertEquals("a\u0000b", SourceReader.decode(data, "x"));
        });

        check("split lines LF", () -> {
            assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb\n"));
            assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb"));
            assertEquals(List.of(), SourceReader.splitLines(""));
        });

        check("split lines CRLF and bare CR", () -> {
            assertEquals(List.of("a", "b"), SourceReader.splitLines("a\r\nb\r\n"));
            assertEquals(List.of("a", "b"), SourceReader.splitLines("a\rb\r"));
            assertEquals(List.of("a", "b", "c", "d"),
                    SourceReader.splitLines("a\r\nb\rc\nd"));
            assertEquals(List.of("a", "", "", "b"), SourceReader.splitLines("a\n\n\r\nb\n"));
        });
    }

    // -- parser ---------------------------------------------------------------

    private static void parserChecks() {
        check("arity table", () -> {
            assertEquals(3, (int) parserArity("add"));
            assertEquals(1, (int) parserArity("remove"));
            assertEquals(1, (int) parserArity("solve"));
            assertEquals(1, (int) parserArity("table"));
            for (String command : List.of("items", "size", "empty", "dump", "clear")) {
                assertEquals(0, (int) parserArity(command));
            }
        });

        check("parse add item", () -> {
            Op op = ScriptParser.parseLine("  add  가  2 3 ", 4);
            assertEquals("add", op.kind());
            assertEquals(List.of("가"), op.args());
            assertEquals(2L, op.weight());
            assertEquals(3L, op.value());
            assertEquals(4, op.line());
            assertEquals(3, op.column());
        });

        check("parse add with tabs and leading zeros", () -> {
            Op op = ScriptParser.parseLine("add\tapple\t007\t0009", 1);
            assertEquals(List.of("apple"), op.args());
            assertEquals(7L, op.weight());
            assertEquals(9L, op.value());
        });

        check("parse remove solve table", () -> {
            Op remove = ScriptParser.parseLine("remove apple", 2);
            assertEquals("remove", remove.kind());
            assertEquals(List.of("apple"), remove.args());
            Op solve = ScriptParser.parseLine("solve 0025", 3);
            assertEquals("solve", solve.kind());
            assertEquals(25, solve.capacity());
            Op table = ScriptParser.parseLine("table 7", 4);
            assertEquals("table", table.kind());
            assertEquals(7, table.capacity());
        });

        check("blank and comment lines", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   \t ", 1));
            assertEquals(null, ScriptParser.parseLine("  # comment", 1));
            assertEquals(null, ScriptParser.parseLine("#", 1));
        });

        check("inline hash is not comment", () -> {
            Op op = ScriptParser.parseLine("add #tag 1 2", 1);
            assertEquals(List.of("#tag"), op.args());
        });

        check("unknown command", () -> {
            assertScriptError(() -> ScriptParser.parseLine("  solve2 3", 5), 5, 3,
                    "unknown command 'solve2'.");
        });

        check("missing arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("remove", 1), 1, 7,
                    "remove requires an argument.");
            assertScriptError(() -> ScriptParser.parseLine("  add a 1", 2), 2, 6,
                    "add requires 3 arguments.");
            assertScriptError(() -> ScriptParser.parseLine("solve", 3), 3, 6,
                    "solve requires an argument.");
        });

        check("extra arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("size now", 7), 7, 6,
                    "unexpected argument 'now'.");
            assertScriptError(() -> ScriptParser.parseLine("add a 1 2 3", 1), 1, 11,
                    "unexpected argument '3'.");
            assertScriptError(() -> ScriptParser.parseLine("solve 5 6", 1), 1, 9,
                    "unexpected argument '6'.");
        });

        check("weight error column in code points", () -> {
            assertScriptError(() -> ScriptParser.parseLine("add 한글 -3 5", 1), 1, 8,
                    "invalid weight '-3': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseLine("add 한글 2 -5", 1), 1, 10,
                    "invalid value '-5': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseLine("solve 한글", 1), 1, 7,
                    "invalid capacity '한글': expected a non-negative integer.");
        });

        check("weight value capacity ranges", () -> {
            assertEquals(Knapsack.MAX_VALUE,
                    ScriptParser.parseWeight("9223372036854775807", 1, 1));
            assertEquals(0L, ScriptParser.parseWeight("0", 1, 1));
            assertEquals(7L, ScriptParser.parseValue("0007", 1, 1));
            assertEquals(1000000, ScriptParser.parseCapacity("1000000", 1, 1));
            assertScriptError(() -> ScriptParser.parseWeight("9223372036854775808", 3, 4),
                    3, 4, "invalid weight '9223372036854775808': exceeds 9223372036854775807.");
            assertScriptError(() -> ScriptParser.parseValue("9223372036854775808", 2, 9),
                    2, 9, "invalid value '9223372036854775808': exceeds 9223372036854775807.");
            assertScriptError(() -> ScriptParser.parseCapacity("1000001", 4, 2), 4, 2,
                    "invalid capacity '1000001': exceeds 1000000.");
            assertScriptError(() -> ScriptParser.parseCapacity("10x", 4, 2), 4, 2,
                    "invalid capacity '10x': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseWeight("+1", 1, 1), 1, 1,
                    "invalid weight '+1': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseWeight("1.5", 1, 1), 1, 1,
                    "invalid weight '1.5': expected a non-negative integer.");
        });

        check("large numbers rejected at parse time", () -> {
            assertScriptError(() -> ScriptParser.parseLine("add a 9223372036854775808 1", 1),
                    1, 7, "invalid weight '9223372036854775808': exceeds 9223372036854775807.");
            assertScriptError(() -> ScriptParser.parseLine("add a 1 9223372036854775808", 1),
                    1, 9, "invalid value '9223372036854775808': exceeds 9223372036854775807.");
            assertScriptError(() -> ScriptParser.parseLine("table 1000001", 1), 1, 7,
                    "invalid capacity '1000001': exceeds 1000000.");
        });

        check("parse skips comments and keeps line numbers", () -> {
            List<Op> ops = ScriptParser.parse(
                    List.of("# c", "", "add a 1 2", "   ", "  # d", "size"));
            assertEquals(2, ops.size());
            assertEquals("add", ops.get(0).kind());
            assertEquals("size", ops.get(1).kind());
            assertEquals(6, ops.get(1).line());
        });

        check("parse whole script catches first error", () -> {
            assertScriptError(() -> ScriptParser.parse(List.of("add a 1 2", "nope", "x")), 2, 1,
                    "unknown command 'nope'.");
            assertScriptError(() -> ScriptParser.parse(List.of("add a 1 2", "add a 1 2", "bogus")),
                    3, 1, "unknown command 'bogus'.");
        });
    }

    private static Integer parserArity(String command) throws Exception {
        var field = ScriptParser.class.getDeclaredField("ARITY");
        field.setAccessible(true);
        @SuppressWarnings("unchecked")
        var map = (java.util.Map<String, Integer>) field.get(null);
        return map.get(command);
    }

    // -- engine ---------------------------------------------------------------

    private static void engineChecks() {
        check("empty script", () -> {
            RunResult result = runScript("");
            assertEquals("", result.output());
            assertEquals(0, result.items());
            assertEquals(0L, result.operations());
            assertEquals(0L, result.adds());
            assertEquals(0L, result.removes());
            assertEquals(0L, result.solves());
            assertEquals(0L, result.dpCells());
            assertEquals(0L, result.transitions());
            assertEquals(0L, result.comparisons());
            assertEquals(null, result.lastCapacity());
            assertEquals(null, result.lastValue());
            assertEquals(null, result.lastWeight());
            assertEquals(null, result.lastChosen());
        });

        check("queries and output", () -> {
            RunResult result = runScript(String.join("\n",
                    "add banana 3 4",
                    "add apple 2 3",
                    "items",
                    "size",
                    "empty",
                    "dump",
                    "solve 4",
                    "table 2",
                    "remove apple",
                    "items",
                    "size",
                    "clear",
                    "empty",
                    "size",
                    "items"));
            assertEquals("[apple(w=2, v=3), banana(w=3, v=4)]\n"
                    + "2\n"
                    + "false\n"
                    + "1: apple (w=2, v=3)\n"
                    + "2: banana (w=3, v=4)\n"
                    + "[banana] = 4 (weight=3/4)\n"
                    + "0: 0 0 0\n"
                    + "1(apple): 0 0 3\n"
                    + "2(banana): 0 0 3\n"
                    + "[banana(w=3, v=4)]\n"
                    + "1\n"
                    + "true\n"
                    + "0\n"
                    + "[]\n", result.output());
        });

        check("counters and peak", () -> {
            RunResult result = runScript(String.join("\n",
                    "add a 2 3",
                    "add b 2 4",
                    "add c 1 1",
                    "solve 3",
                    "remove b",
                    "solve 2",
                    "clear",
                    "add d 1 1"));
            assertEquals(1, result.items());
            assertEquals(3, result.peakItems());
            assertEquals(8L, result.operations());
            assertEquals(4L, result.adds());
            assertEquals(1L, result.removes());
            assertEquals(2L, result.solves());
            assertEquals(25L, result.dpCells());
            assertEquals(18L, result.transitions());
            assertEquals(10L, result.comparisons());
            assertEquals(null, result.lastCapacity());
            assertEquals("[b, c] = 5 (weight=3/3)\n[a] = 3 (weight=2/2)\n", result.output());
        });

        check("runtime error position", () -> {
            assertScriptError(() -> runScript("  add a 1 2\nadd a 2 3"), 2, 1,
                    "item 'a' already exists.");
            assertScriptError(() -> runScript("add a 1 2\n  remove b"), 2, 3,
                    "item 'b' does not exist.");
        });

        check("overflow error position", () -> {
            assertScriptError(() -> runScript(
                    "add a 1 9223372036854775807\nadd b 1 1\n  solve 2"), 3, 3,
                    "value overflow on item 'b' at capacity 2.");
            assertScriptError(() -> runScript(
                    "add a 1 9223372036854775807\nadd b 1 1\ntable 2"), 3, 1,
                    "value overflow on item 'b' at capacity 2.");
        });

        check("cell cap error position", () -> {
            StringBuilder script = new StringBuilder();
            for (int index = 0; index < 101; index++) {
                script.append("add i").append(index).append(" 1 1\n");
            }
            script.append("  solve 1000000");
            assertScriptError(() -> runScript(script.toString()), 102, 3,
                    "DP table needs 102 x 1000001 = 102000102 cells, exceeding the 4000000-cell limit.");
        });

        check("table output limit error position", () -> {
            StringBuilder script = new StringBuilder();
            for (int index = 0; index < 10; index++) {
                script.append("add i").append(index).append(" 1 1\n");
            }
            script.append("  table 200");
            assertScriptError(() -> runScript(script.toString()), 11, 3,
                    "table output is limited to 2000 cells (this table needs 2211).");
        });

        check("syntax error beats earlier runtime error", () -> {
            assertScriptError(() -> runScript("add a 1 2\nadd a 1 2\nbogus"), 3, 1,
                    "unknown command 'bogus'.");
        });

        check("failure stops remaining operations", () -> {
            assertScriptError(() -> runScript("solve 3\nadd a 1 2\nadd a 1 2\nsolve 3"), 3, 1,
                    "item 'a' already exists.");
        });
    }

    // -- reports --------------------------------------------------------------

    private static RunResult sampleResult() {
        return new RunResult(3, 4, 9, 4, 1, 2, 30, 20, 14, 5L, 7L, 5L, List.of("a", "c"),
                "[a, c] = 7 (weight=5/5)\n");
    }

    private static void reportChecks() {
        check("stats rows and padding", () -> {
            String text = Report.renderStats(sampleResult());
            String[] lines = text.split("\n", -1);
            assertEquals(14, lines.length);
            for (int index = 0; index < 13; index++) {
                assertEquals("  ", lines[index].substring(20, 22));
            }
        });

        check("stats values", () -> {
            String[] lines = Report.renderStats(sampleResult()).split("\n");
            assertEquals(13, lines.length);
            assertEquals("items                 3", lines[0]);
            assertEquals("peakItems             4", lines[1]);
            assertEquals("operations            9", lines[2]);
            assertEquals("adds                  4", lines[3]);
            assertEquals("removes               1", lines[4]);
            assertEquals("solves                2", lines[5]);
            assertEquals("dpCells               30", lines[6]);
            assertEquals("transitions           20", lines[7]);
            assertEquals("comparisons           14", lines[8]);
            assertEquals("lastCapacity          5", lines[9]);
            assertEquals("lastValue             7", lines[10]);
            assertEquals("lastWeight            5", lines[11]);
            assertEquals("lastChosen            [a, c]", lines[12]);
        });

        check("stats absent values are dashes", () -> {
            RunResult result = new RunResult(0, 0, 0, 0, 0, 0, 0, 0, 0, null, null, null, null,
                    "");
            String[] lines = Report.renderStats(result).split("\n");
            assertEquals("lastCapacity          -", lines[9]);
            assertEquals("lastValue             -", lines[10]);
            assertEquals("lastWeight            -", lines[11]);
            assertEquals("lastChosen            -", lines[12]);
        });

        check("stats empty chosen list is brackets", () -> {
            RunResult result = new RunResult(0, 0, 1, 0, 0, 1, 1, 0, 0, 0L, 0L, 0L, List.of(), "");
            String[] lines = Report.renderStats(result).split("\n");
            assertEquals("lastCapacity          0", lines[9]);
            assertEquals("lastChosen            []", lines[12]);
        });

        check("json quote escapes", () -> {
            assertEquals("\"abc\"", Report.jsonQuote("abc"));
            assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c"));
            assertEquals("\"a\\nb\\rc\\td\"", Report.jsonQuote("a\nb\rc\td"));
            assertEquals("\"\\b\\f\"", Report.jsonQuote("\b\f"));
            assertEquals("\"\\u0000\\u0001\\u001f\"", Report.jsonQuote("\u0000\u0001\u001f"));
            assertEquals("\"가\uD83D\uDC4B\"", Report.jsonQuote("가\uD83D\uDC4B"));
        });
    }

    private static void jsonChecks() {
        check("json all fields", () -> {
            String text = Report.renderJson(sampleResult());
            assertTrue(text.endsWith("}\n"), "ends with newline");
            List<String> keys = new ArrayList<>();
            for (String line : text.split("\n")) {
                String trimmed = line.trim();
                if (trimmed.startsWith("\"")) {
                    keys.add(trimmed.substring(1, trimmed.indexOf('"', 1)));
                }
            }
            assertEquals(List.of("items", "peakItems", "operations", "adds", "removes",
                    "solves", "dpCells", "transitions", "comparisons", "lastCapacity",
                    "lastValue", "lastWeight", "lastChosen"), keys);
            assertTrue(text.contains("  \"lastCapacity\": 5,\n"), "lastCapacity");
            assertTrue(text.contains("  \"lastValue\": 7,\n"), "lastValue");
            assertTrue(text.contains("  \"lastWeight\": 5,\n"), "lastWeight");
            assertTrue(text.contains("  \"lastChosen\": [\"a\", \"c\"]\n"), "lastChosen");
        });

        check("json nulls", () -> {
            RunResult result = new RunResult(0, 0, 0, 0, 0, 0, 0, 0, 0, null, null, null, null,
                    "");
            String text = Report.renderJson(result);
            assertTrue(text.contains("\"lastCapacity\": null,"), "lastCapacity null");
            assertTrue(text.contains("\"lastValue\": null,"), "lastValue null");
            assertTrue(text.contains("\"lastWeight\": null,"), "lastWeight null");
            assertTrue(text.contains("\"lastChosen\": null\n"), "lastChosen null");
        });

        check("json empty chosen is array", () -> {
            RunResult result = new RunResult(0, 0, 1, 0, 0, 1, 1, 0, 0, 0L, 0L, 0L, List.of(), "");
            assertTrue(Report.renderJson(result).contains("\"lastChosen\": []\n"),
                    "empty array");
        });

        check("json non-ascii and escapes readable", () -> {
            RunResult result = new RunResult(1, 1, 1, 1, 0, 0, 0, 0, 0, null, null, null,
                    List.of("안녕", "a\"b", "\uD83D\uDC4B", "\uE000"), "");
            String text = Report.renderJson(result);
            assertTrue(text.contains(
                    "\"lastChosen\": [\"안녕\", \"a\\\"b\", \"\uD83D\uDC4B\", \"\uE000\"]"),
                    "escaped non-ascii list");
        });

        check("key width is 20", () -> {
            assertEquals(20, Report.KEY_WIDTH);
        });
    }

    // -- CLI usage ------------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse args defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "json");
            assertFalse(options.asStats(), "stats");
            assertFalse(options.wantHelp(), "help");
        });

        check("parse args flags and order", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.knap", "--stats"});
            assertEquals("script.knap", options.file());
            assertTrue(options.asStats(), "stats");
            Cli.Options afterDoubleDash = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", afterDoubleDash.file());
            assertFalse(afterDoubleDash.asStats(), "stats after --");
            assertEquals("-", Cli.parseArgs(new String[] {"-"}).file());
        });

        check("help text", () -> {
            CliResult result = cli("--help");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
            assertEquals(Cli.USAGE, cli("-h").out());
        });

        check("help wins over file count and conflicts", () -> {
            CliResult result = cli("a", "b", "--help");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            result = cli("--json", "--stats", "--help");
            assertEquals(Cli.EXIT_OK, result.status());
        });

        check("usage errors", () -> {
            CliResult result = cli("--bogus");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'knapops --help' for more information.\n", result.err());
            result = cli("-v");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: unknown option '-v'.\n"
                    + "Try 'knapops --help' for more information.\n", result.err());
            result = cli("a.knap", "b.knap");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: expected at most one input file, got 2.\n"
                    + "Try 'knapops --help' for more information.\n", result.err());
            result = cli("--json", "--stats");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: options '--json' and '--stats' cannot be used together.\n"
                    + "Try 'knapops --help' for more information.\n", result.err());
        });

        check("unknown option beats help when earlier", () -> {
            CliResult result = cli("--help", "--bogus");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'knapops --help' for more information.\n", result.err());
        });
    }

    private static void cliRunChecks() {
        check("stdin script", () -> {
            CliResult result = cli(new String[0],
                    "add a 2 3\nadd b 3 4\nsolve 5\nitems\nsize\n".getBytes(
                            StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a, b] = 7 (weight=5/5)\n"
                    + "[a(w=2, v=3), b(w=3, v=4)]\n"
                    + "2\n", result.out());
            assertEquals("", result.err());
        });

        check("stdin with dash", () -> {
            CliResult result = cli(new String[] {"-"}, "empty\n".getBytes(
                    StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("true\n", result.out());
        });

        check("file input", () -> {
            Path path = write("script.knap",
                    "add apple 2 3\nadd pear 3 5\nsolve 4\ntable 2\n".getBytes(
                            StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[pear] = 5 (weight=3/4)\n"
                    + "0: 0 0 0\n"
                    + "1(apple): 0 0 3\n"
                    + "2(pear): 0 0 3\n", result.out());
            assertEquals("", result.err());
        });

        check("stats and json from file", () -> {
            Path path = write("s.knap", "add a 1 2\nsolve 1\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult stats = cli("--stats", path.toString());
            assertEquals(Cli.EXIT_OK, stats.status());
            assertTrue(stats.out().contains("lastChosen            [a]\n"), "stats chosen");
            assertTrue(stats.out().contains("lastValue             2\n"), "stats value");
            CliResult json = cli(path.toString(), "--json");
            assertEquals(Cli.EXIT_OK, json.status());
            assertTrue(json.out().contains("\"lastChosen\": [\"a\"]"), "json chosen");
            assertTrue(json.out().contains("\"lastCapacity\": 1,"), "json capacity");
        });

        check("double dash file", () -> {
            Path path = tempDir.resolve("--stats");
            Files.write(path, "add a 2 5\nsolve 2\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli("--", path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a] = 5 (weight=2/2)\n", result.out());
        });

        check("script error message", () -> {
            CliResult result = cli(new String[0], "add a 1 2\nadd a 1 2\n".getBytes(
                    StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: item 'a' already exists.\n",
                    result.err());
        });

        check("runtime error prints no partial output", () -> {
            CliResult result = cli(new String[0],
                    "add a 1 2\nsize\nadd a 1 2\nsize\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("line 3"), "line 3");
        });

        check("overflow error message", () -> {
            CliResult result = cli(new String[0],
                    ("add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n").getBytes(
                            StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 1: value overflow on item 'b' at capacity 2.\n",
                    result.err());
        });

        check("BOM and CRLF", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a', 'd', 'd', ' ',
                'a', ' ', '1', ' ', '2', '\r', '\n', 'a', 'd', 'd', ' ', 'b', ' ', '1', ' ',
                '3', '\r', '\n', 's', 'o', 'l', 'v', 'e', ' ', '1', '\r', '\n'};
            CliResult result = cli(new String[0], data);
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[b] = 3 (weight=1/1)\n", result.out());
        });

        check("bare CR", () -> {
            CliResult result = cli(new String[0],
                    "add a 1 2\radd b 1 3\rsolve 1\r".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[b] = 3 (weight=1/1)\n", result.out());
        });

        check("korean error message", () -> {
            CliResult result = cli(new String[0],
                    "add 가 1 2\nremove 가\nremove 가\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 3, column 1: item '가' does not exist.\n",
                    result.err());
        });

        check("blank and comment only script", () -> {
            CliResult result = cli(new String[0], "# only a comment\n\n   \n".getBytes(
                    StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
    }

    private static void cliInputChecks() {
        check("missing file exits three", () -> {
            CliResult result = cli("no-such-file.knap");
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: cannot read 'no-such-file.knap': No such file or directory\n",
                    result.err());
        });

        check("directory exits three", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    "directory error message");
        });

        check("invalid UTF-8 exits three", () -> {
            byte[] data = "add a 1 2\n".getBytes(StandardCharsets.UTF_8);
            byte[] broken = Arrays.copyOf(data, data.length + 2);
            broken[data.length] = (byte) 0xFF;
            broken[data.length + 1] = '\n';
            Path path = write("bad-utf8.knap", broken);
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 10).\n",
                    result.err());
        });

        check("invalid UTF-8 from stdin names stdin", () -> {
            byte[] data = "add a 1 2\n".getBytes(StandardCharsets.UTF_8);
            byte[] broken = Arrays.copyOf(data, data.length + 2);
            broken[data.length] = (byte) 0xFF;
            broken[data.length + 1] = '\n';
            CliResult result = cli(new String[0], broken);
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 10).\n",
                    result.err());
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
