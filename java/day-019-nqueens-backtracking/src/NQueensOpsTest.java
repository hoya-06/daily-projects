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
 * Day 19 — tests for the N-Queens solver (iterative backtracking, constraint
 * arrays, fixed queens, counters), the script parser, the engine, the two
 * reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out NQueensOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class NQueensOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private static final int[] OEIS_A000170 = {
        0, 1, 0, 0, 2, 10, 4, 40, 92, 352, 724, 2680, 14200
    };

    private NQueensOpsTest() {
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
        tempDir = Files.createTempDirectory("nqueensops-test-");
        helperChecks();
        solverChecks();
        solutionValidityChecks();
        fixedQueenChecks();
        counterChecks();
        referenceChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
        reportChecks();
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

    private static void assertThrowsMessage(String expected, Check body) {
        try {
            body.run();
        } catch (Exception e) {
            assertEquals(expected, e.getMessage());
            return;
        }
        throw new AssertionError("expected an exception with message <" + expected + ">");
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

    private static String scriptError(String path, int line, int column, String message) {
        return "Error: " + path + ": line " + line + ", column " + column + ": " + message + "\n";
    }

    private static String stringError(int line, int column, String message) {
        return scriptError("<stdin>", line, column, message);
    }

    private static List<String> lines(String text) {
        List<String> result = new ArrayList<>();
        int start = 0;
        for (int index = 0; index < text.length(); index++) {
            if (text.charAt(index) == '\n') {
                result.add(text.substring(start, index));
                start = index + 1;
            }
        }
        if (start < text.length()) {
            result.add(text.substring(start));
        }
        return result;
    }

    private static int[] parseSolution(String text) {
        assertTrue(text.startsWith("[") && text.endsWith("]"), "solution brackets: " + text);
        String body = text.substring(1, text.length() - 1);
        String[] parts = body.split(", ");
        int[] solution = new int[parts.length];
        for (int index = 0; index < parts.length; index++) {
            solution[index] = Integer.parseInt(parts[index]);
        }
        return solution;
    }

    private static boolean isValidSolution(int[] solution, int size, int[] fixed) {
        if (solution.length != size) {
            return false;
        }
        boolean[] seen = new boolean[size];
        for (int row = 0; row < size; row++) {
            int column = solution[row];
            if (column < 0 || column >= size || seen[column]) {
                return false;
            }
            seen[column] = true;
            for (int other = 0; other < row; other++) {
                if (Math.abs(solution[other] - column) == row - other) {
                    return false;
                }
            }
            if (fixed != null && fixed[row] >= 0 && fixed[row] != column) {
                return false;
            }
        }
        return true;
    }

    private static void reportResults() {
        for (String failure : failures) {
            System.out.println("FAIL: " + failure);
        }
        if (!failures.isEmpty()) {
            System.out.println(failures.size() + " of " + (passed + failures.size())
                    + " checks failed.");
            System.exit(1);
        }
        System.out.println(passed + " checks passed.");
    }

    // -- helpers ------------------------------------------------------------

    private static void helperChecks() {
        check("format solution", () ->
                assertEquals("[1, 3, 0, 2]", NQueens.formatSolution(new int[] {1, 3, 0, 2})));
        check("format single", () ->
                assertEquals("[0]", NQueens.formatSolution(new int[] {0})));
        check("format board 4", () -> assertEquals(
                List.of(". Q . .", ". . . Q", "Q . . .", ". . Q ."),
                NQueens.formatBoard(new int[] {1, 3, 0, 2})));
        check("format board 1", () ->
                assertEquals(List.of("Q"), NQueens.formatBoard(new int[] {0})));
        check("defaults", () -> {
            NQueens solver = new NQueens();
            assertEquals(8, solver.size());
            assertEquals(0, solver.fixedCount());
            assertEquals(null, solver.lastSolution());
            assertEquals(10, NQueens.DEFAULT_LIST_LIMIT);
            assertEquals(16, NQueens.MAX_SIZE);
            assertEquals(13, NQueens.COUNT_LIMIT);
            assertEquals(1000, NQueens.MAX_LIST_LIMIT);
            assertEquals(8, NQueens.DEFAULT_SIZE);
        });
    }

    // -- solver -------------------------------------------------------------

    private static void solverChecks() {
        check("solve 4", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            assertEquals(List.of("[1, 3, 0, 2]", ". Q . .", ". . . Q", "Q . . .", ". . Q ."),
                    solver.solve());
            assertEquals("[1, 3, 0, 2]", NQueens.formatSolution(solver.lastSolution()));
            assertEquals(1L, solver.solves());
            assertEquals(1L, solver.solutionsFound());
        });
        check("solve 1", () -> {
            NQueens solver = new NQueens();
            solver.setSize(1);
            assertEquals(List.of("[0]", "Q"), solver.solve());
        });
        check("solve 2 and 3 have no solution", () -> {
            for (int size : new int[] {2, 3}) {
                NQueens solver = new NQueens();
                solver.setSize(size);
                assertEquals(List.of("no solution."), solver.solve());
                assertEquals(null, solver.lastSolution());
                assertEquals(1L, solver.solves());
                assertEquals(0L, solver.solutionsFound());
                assertEquals(List.of("no solution."), solver.solve());
            }
        });
        check("oeis counts 1..12", () -> {
            for (int size = 1; size <= 12; size++) {
                NQueens solver = new NQueens();
                solver.setSize(size);
                assertEquals(List.of(Integer.toString(OEIS_A000170[size])), solver.count());
                assertEquals(1L, solver.counts());
                assertEquals((long) OEIS_A000170[size], solver.solutionsFound());
            }
        });
        check("list all 4", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            assertEquals(List.of("[1, 3, 0, 2]", "[2, 0, 3, 1]"), solver.listSolutions(10));
            assertEquals(1L, solver.lists());
            assertEquals(2L, solver.solutionsFound());
            assertEquals(null, solver.lastSolution());
        });
        check("list limit stops search", () -> {
            NQueens solver = new NQueens();
            solver.setSize(8);
            List<String> listed = solver.listSolutions(5);
            assertEquals(5, listed.size());
            assertEquals(5L, solver.solutionsFound());
            assertEquals("[0, 4, 7, 5, 2, 6, 1, 3]", listed.get(0));
            long earlyNodes = solver.nodesVisited();
            solver.count();
            assertTrue(solver.nodesVisited() - earlyNodes > earlyNodes,
                    "count must explore more than list 5");
        });
        check("list empty when unsolvable", () -> {
            NQueens solver = new NQueens();
            solver.setSize(3);
            assertEquals(List.of(), solver.listSolutions(10));
            assertEquals(1L, solver.lists());
            assertEquals(0L, solver.solutionsFound());
        });
        check("first solution equals list[0]", () -> {
            for (int size = 1; size <= 8; size++) {
                if (size == 2 || size == 3) {
                    continue;
                }
                NQueens solver = new NQueens();
                solver.setSize(size);
                solver.solve();
                List<String> listed = solver.listSolutions(1000);
                assertEquals(NQueens.formatSolution(solver.lastSolution()), listed.get(0));
            }
        });
        check("no solution clears previous last solution", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.solve();
            assertTrue(solver.lastSolution() != null, "solution present");
            solver.setSize(3);
            assertEquals(null, solver.lastSolution());
            solver.setSize(4);
            solver.solve();
            solver.place(0, 0);
            assertEquals(null, solver.lastSolution());
            assertEquals(List.of("no solution."), solver.solve());
            assertEquals(null, solver.lastSolution());
        });
        check("count limit 14", () -> {
            NQueens solver = new NQueens();
            solver.setSize(14);
            try {
                solver.count();
                throw new AssertionError("count should be refused at N=14");
            } catch (NQueensException e) {
                assertEquals("board size 14 exceeds the count limit of 13.", e.getMessage());
            }
            assertEquals(0L, solver.counts());
            assertEquals(0L, solver.nodesVisited());
        });
        check("count 13 allowed", () -> {
            NQueens solver = new NQueens();
            solver.setSize(13);
            assertEquals(List.of("73712"), solver.count());
        });
        check("solve and list 16", () -> {
            NQueens solver = new NQueens();
            solver.setSize(16);
            List<String> solved = solver.solve();
            int[] solution = parseSolution(solved.get(0));
            assertTrue(isValidSolution(solution, 16, null), "valid 16-queens solution");
            assertEquals(17, solved.size());
            List<String> listed = solver.listSolutions(3);
            assertEquals(3, listed.size());
            assertEquals(solved.get(0), listed.get(0));
        });
        check("clear resets board keeps counters", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.place(0, 1);
            solver.solve();
            solver.count();
            long solves = solver.solves();
            long nodes = solver.nodesVisited();
            long placements = solver.placements();
            long backtracks = solver.backtracks();
            long checks = solver.constraintChecks();
            long found = solver.solutionsFound();
            solver.clear();
            assertEquals(8, solver.size());
            assertEquals(0, solver.fixedCount());
            assertEquals(null, solver.lastSolution());
            assertEquals(solves, solver.solves());
            assertEquals(nodes, solver.nodesVisited());
            assertEquals(placements, solver.placements());
            assertEquals(backtracks, solver.backtracks());
            assertEquals(checks, solver.constraintChecks());
            assertEquals(found, solver.solutionsFound());
        });
    }

    private static void solutionValidityChecks() {
        check("all listed solutions valid and sorted", () -> {
            for (int size : new int[] {1, 4, 5, 6, 7}) {
                NQueens solver = new NQueens();
                solver.setSize(size);
                List<String> listed = solver.listSolutions(1000);
                assertEquals(OEIS_A000170[size], listed.size());
                String previous = null;
                List<String> seen = new ArrayList<>();
                for (String text : listed) {
                    int[] solution = parseSolution(text);
                    assertTrue(isValidSolution(solution, size, null), "invalid: " + text);
                    if (previous != null) {
                        assertTrue(compareSolutions(parseSolution(previous), solution) < 0,
                                "not lexicographic: " + previous + " then " + text);
                    }
                    assertFalse(seen.contains(text), "duplicate " + text);
                    seen.add(text);
                    previous = text;
                }
            }
        });
        check("every listed 8-queens solution valid", () -> {
            NQueens solver = new NQueens();
            solver.setSize(8);
            List<String> listed = solver.listSolutions(1000);
            assertEquals(92, listed.size());
            for (String text : listed) {
                assertTrue(isValidSolution(parseSolution(text), 8, null), text);
            }
        });
    }

    private static int compareSolutions(int[] left, int[] right) {
        for (int index = 0; index < left.length; index++) {
            if (left[index] != right[index]) {
                return Integer.compare(left[index], right[index]);
            }
        }
        return 0;
    }

    private static void fixedQueenChecks() {
        check("place and solve", () -> {
            NQueens solver = new NQueens();
            solver.setSize(8);
            solver.place(0, 4);
            solver.place(2, 1);
            assertEquals(2, solver.fixedCount());
            String first = solver.solve().get(0);
            int[] solution = parseSolution(first);
            assertTrue(isValidSolution(solution, 8, null), first);
            assertEquals(4, solution[0]);
            assertEquals(1, solution[2]);
            assertEquals("[4, 6, 1, 3, 7, 0, 2, 5]", first);
        });
        check("place duplicate", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.place(1, 2);
            assertThrowsMessage("a queen is already fixed at (1, 2).", () -> solver.place(1, 2));
        });
        check("place conflicts", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.place(1, 2);
            int[][] conflicts = {{1, 0}, {0, 2}, {0, 1}, {3, 0}, {2, 1}, {0, 3}};
            for (int[] position : conflicts) {
                int row = position[0];
                int col = position[1];
                assertThrowsMessage("queen at (" + row + ", " + col
                        + ") conflicts with fixed queen at (1, 2).",
                        () -> solver.place(row, col));
            }
        });
        check("place outside board", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            assertThrowsMessage("position (4, 0) is outside the 4 x 4 board.",
                    () -> solver.place(4, 0));
            assertThrowsMessage("position (0, 9) is outside the 4 x 4 board.",
                    () -> solver.place(0, 9));
        });
        check("conflict reports first fixed queen in row order", () -> {
            NQueens solver = new NQueens();
            solver.setSize(8);
            solver.place(5, 2);
            solver.place(1, 7);
            assertThrowsMessage("queen at (5, 7) conflicts with fixed queen at (1, 7).",
                    () -> solver.place(5, 7));
        });
        check("remove", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.place(0, 1);
            solver.remove(0, 1);
            assertEquals(0, solver.fixedCount());
            assertThrowsMessage("no fixed queen at (0, 1).", () -> solver.remove(0, 1));
            assertThrowsMessage("position (4, 0) is outside the 4 x 4 board.",
                    () -> solver.remove(4, 0));
        });
        check("size and place reset last solution", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.place(0, 1);
            solver.solve();
            solver.setSize(4);
            assertEquals(0, solver.fixedCount());
            assertEquals(null, solver.lastSolution());
        });
        check("fixed partial board no solution", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.place(0, 0);
            assertEquals(List.of("no solution."), solver.solve());
            assertEquals(List.of("0"), solver.count());
        });
        check("fixed queens respected by list and count", () -> {
            NQueens solver = new NQueens();
            solver.setSize(6);
            solver.place(0, 1);
            assertEquals(List.of("[1, 3, 5, 0, 2, 4]"), solver.listSolutions(1000));
            assertEquals(List.of("1"), solver.count());
        });
        check("fixed all rows", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            int[] columns = {2, 0, 3, 1};
            for (int row = 0; row < 4; row++) {
                solver.place(row, columns[row]);
            }
            assertEquals(4, solver.fixedCount());
            assertEquals(List.of("[2, 0, 3, 1]", ". . Q .", "Q . . .", ". . . Q", ". Q . ."),
                    solver.solve());
            assertEquals(List.of("1"), solver.count());
        });
        check("fixed queen on unsolvable size", () -> {
            NQueens solver = new NQueens();
            solver.setSize(3);
            solver.place(0, 0);
            assertEquals(List.of("no solution."), solver.solve());
            assertEquals(7L, solver.nodesVisited());
        });
        check("dump read-only", () -> {
            NQueens solver = new NQueens();
            assertEquals("size: 8", solver.dumpLines().get(0));
            assertEquals("fixed: []", solver.dumpLines().get(1));
            assertEquals(3 + 8, solver.dumpLines().size());
            solver.setSize(4);
            solver.place(2, 1);
            solver.place(0, 0);
            assertEquals(List.of("size: 4", "fixed: [(0, 0), (2, 1)]", "board:",
                    "Q . . .", ". . . .", ". Q . .", ". . . ."), solver.dumpLines());
            assertEquals(0L, solver.solves() + solver.counts() + solver.lists());
            assertEquals(0L, solver.nodesVisited());
        });
    }

    private static void counterChecks() {
        check("counters solve 4", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.solve();
            assertEquals(26L, solver.nodesVisited());
            assertEquals(8L, solver.placements());
            assertEquals(4L, solver.backtracks());
            assertEquals(53L, solver.constraintChecks());
        });
        check("counters count 4", () -> {
            NQueens solver = new NQueens();
            solver.setSize(4);
            solver.count();
            assertEquals(60L, solver.nodesVisited());
            assertEquals(16L, solver.placements());
            assertEquals(14L, solver.backtracks());
            assertEquals(115L, solver.constraintChecks());
            assertEquals(2L, solver.solutionsFound());
        });
        check("counters count 2", () -> {
            NQueens solver = new NQueens();
            solver.setSize(2);
            solver.count();
            assertEquals(6L, solver.nodesVisited());
            assertEquals(2L, solver.placements());
            assertEquals(2L, solver.backtracks());
            assertEquals(13L, solver.constraintChecks());
            assertEquals(0L, solver.solutionsFound());
        });
        check("counters solve 1", () -> {
            NQueens solver = new NQueens();
            solver.setSize(1);
            solver.solve();
            assertEquals(1L, solver.nodesVisited());
            assertEquals(1L, solver.placements());
            assertEquals(0L, solver.backtracks());
            assertEquals(3L, solver.constraintChecks());
        });
        check("counters count 8", () -> {
            NQueens solver = new NQueens();
            solver.setSize(8);
            solver.count();
            assertEquals(15720L, solver.nodesVisited());
            assertEquals(2056L, solver.placements());
            assertEquals(1964L, solver.backtracks());
            assertEquals(24648L, solver.constraintChecks());
            assertEquals(92L, solver.solutionsFound());
            assertTrue(solver.backtracks() < solver.placements(), "backtracks < placements");
            assertTrue(solver.constraintChecks() < 3 * solver.nodesVisited(),
                    "checks < 3 * nodes");
            assertTrue(solver.constraintChecks() >= solver.nodesVisited(), "checks >= nodes");
        });
        check("counters repeat exactly", () -> {
            long[] first = snapshot();
            long[] second = snapshot();
            assertTrue(Arrays.equals(first, second), "counters deterministic");
        });
    }

    private static long[] snapshot() throws Exception {
        NQueens solver = new NQueens();
        solver.setSize(6);
        solver.solve();
        solver.count();
        solver.listSolutions(7);
        return new long[] {solver.nodesVisited(), solver.placements(), solver.backtracks(),
            solver.constraintChecks(), solver.solutionsFound()};
    }

    /** Independent recursive reference (same counter rules, recursion instead of a stack). */
    private static long[] reference(int size, int[] fixed, int limit, boolean hasLimit) {
        boolean[] colUsed = new boolean[size];
        boolean[] diagSum = new boolean[2 * size - 1];
        boolean[] diagDiff = new boolean[2 * size - 1];
        long[] counts = new long[5]; // nodes, placements, backtracks, checks, found
        referenceWalk(0, size, fixed, colUsed, diagSum, diagDiff, counts, limit, hasLimit);
        return counts;
    }

    private static boolean referenceWalk(int row, int size, int[] fixed, boolean[] colUsed,
            boolean[] diagSum, boolean[] diagDiff, long[] counts, int limit, boolean hasLimit) {
        int[] candidates = fixed[row] >= 0 ? new int[] {fixed[row]} : range(size);
        for (int col : candidates) {
            if (hasLimit && counts[4] >= limit) {
                return true;
            }
            counts[0]++;
            counts[3]++;
            if (colUsed[col]) {
                continue;
            }
            counts[3]++;
            if (diagSum[row + col]) {
                continue;
            }
            counts[3]++;
            if (diagDiff[row - col + size - 1]) {
                continue;
            }
            colUsed[col] = true;
            diagSum[row + col] = true;
            diagDiff[row - col + size - 1] = true;
            counts[1]++;
            if (row == size - 1) {
                counts[4]++;
                if (hasLimit && counts[4] >= limit) {
                    return true;
                }
            } else if (referenceWalk(row + 1, size, fixed, colUsed, diagSum, diagDiff,
                    counts, limit, hasLimit)) {
                return true;
            }
            colUsed[col] = false;
            diagSum[row + col] = false;
            diagDiff[row - col + size - 1] = false;
        }
        if (row > 0) {
            counts[2]++;
        }
        return false;
    }

    private static int[] range(int size) {
        int[] values = new int[size];
        for (int index = 0; index < size; index++) {
            values[index] = index;
        }
        return values;
    }

    private static void referenceChecks() {
        check("reference agreement N=1..8 all modes", () -> {
            for (int size = 1; size <= 8; size++) {
                for (int mode = 0; mode < 4; mode++) {
                    int[] fixed = new int[size];
                    Arrays.fill(fixed, -1);
                    long[] expected;
                    NQueens solver = new NQueens();
                    solver.setSize(size);
                    if (mode == 0) {
                        expected = reference(size, fixed, 0, false);
                        solver.count();
                    } else if (mode == 1) {
                        expected = reference(size, fixed, 1, true);
                        solver.solve();
                    } else {
                        int limit = mode == 2 ? 3 : 10;
                        expected = reference(size, fixed, limit, true);
                        solver.listSolutions(limit);
                    }
                    long[] actual = {solver.nodesVisited(), solver.placements(),
                        solver.backtracks(), solver.constraintChecks(), solver.solutionsFound()};
                    assertTrue(Arrays.equals(expected, actual),
                            "size " + size + " mode " + mode + " expected "
                                    + Arrays.toString(expected) + " got " + Arrays.toString(actual));
                }
            }
        });
        check("reference agreement random fixed boards", () -> {
            Random random = new Random(20261231L);
            for (int trial = 0; trial < 60; trial++) {
                int size = 1 + random.nextInt(7);
                int[] fixed = new int[size];
                Arrays.fill(fixed, -1);
                boolean[] usedCol = new boolean[size];
                boolean[] usedSum = new boolean[2 * size - 1];
                boolean[] usedDiff = new boolean[2 * size - 1];
                int attempts = random.nextInt(size + 1);
                for (int attempt = 0; attempt < attempts; attempt++) {
                    int row = random.nextInt(size);
                    int col = random.nextInt(size);
                    if (fixed[row] >= 0 || usedCol[col] || usedSum[row + col]
                            || usedDiff[row - col + size - 1]) {
                        continue;
                    }
                    fixed[row] = col;
                    usedCol[col] = true;
                    usedSum[row + col] = true;
                    usedDiff[row - col + size - 1] = true;
                }
                int limit = 1 + random.nextInt(4);
                long[] expected = reference(size, fixed, limit, true);
                NQueens solver = new NQueens();
                solver.setSize(size);
                for (int row = 0; row < size; row++) {
                    if (fixed[row] >= 0) {
                        solver.place(row, fixed[row]);
                    }
                }
                solver.listSolutions(limit);
                long[] actual = {solver.nodesVisited(), solver.placements(),
                    solver.backtracks(), solver.constraintChecks(), solver.solutionsFound()};
                assertTrue(Arrays.equals(expected, actual), "trial " + trial);
            }
        });
    }

    // -- source reader ------------------------------------------------------

    private static void sourceChecks() {
        check("decode plain", () -> assertEquals("size 4\n", SourceReader.decode(
                "size 4\n".getBytes(StandardCharsets.UTF_8), "t")));
        check("decode drops one BOM", () -> assertEquals("solve\n", SourceReader.decode(
                new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 's', 'o', 'l', 'v', 'e', '\n'},
                "t")));
        check("decode double BOM keeps second", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, (byte) 0xEF, (byte) 0xBB,
                (byte) 0xBF, 's'};
            assertEquals("\uFEFFs", SourceReader.decode(data, "t"));
        });
        check("invalid UTF-8 offset", () -> assertThrowsMessage(
                "'script.nq' is not valid UTF-8 (byte offset 6).", () -> SourceReader.decode(
                        new byte[] {'s', 'o', 'l', 'v', 'e', '\n', (byte) 0xFF}, "script.nq")));
        check("overlong and surrogate rejected", () -> {
            assertThrowsMessage("'n' is not valid UTF-8 (byte offset 0).", () ->
                    SourceReader.decode(new byte[] {(byte) 0xC0, (byte) 0xAF}, "n"));
            assertThrowsMessage("'n' is not valid UTF-8 (byte offset 1).", () ->
                    SourceReader.decode(new byte[] {'a', (byte) 0xED, (byte) 0xA0, (byte) 0x80}, "n"));
            assertThrowsMessage("'n' is not valid UTF-8 (byte offset 2).", () ->
                    SourceReader.decode(new byte[] {'a', 'b', (byte) 0xF4, (byte) 0x90,
                            (byte) 0x80, (byte) 0x80}, "n"));
        });
        check("split lines terminators", () -> {
            assertEquals(List.of("a", "b", "c", "d"), SourceReader.splitLines("a\nb\r\nc\rd"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\n"));
            assertEquals(List.of(), SourceReader.splitLines(""));
            assertEquals(List.of("", ""), SourceReader.splitLines("\n\n"));
            assertEquals(List.of("a", ""), SourceReader.splitLines("a\r\r\n"));
        });
    }

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("blank and comment lines", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   \t ", 1));
            assertEquals(null, ScriptParser.parseLine("# comment", 1));
            assertEquals(null, ScriptParser.parseLine("  \t# indented", 1));
        });
        check("hash after command is a token", () -> {
            try {
                ScriptParser.parseLine("solve # comment", 3);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(3, e.line());
                assertEquals(7, e.column());
                assertEquals("unexpected argument '#'.", e.getMessage());
            }
        });
        check("commands and arity", () -> {
            assertEquals(Op.plain("solve", 1, 1), ScriptParser.parseLine("solve", 1));
            assertEquals(Op.plain("count", 1, 1), ScriptParser.parseLine("count", 1));
            assertEquals(Op.plain("dump", 1, 1), ScriptParser.parseLine("dump", 1));
            assertEquals(Op.plain("clear", 1, 1), ScriptParser.parseLine("clear", 1));
            assertEquals(Op.plain("solve", 1, 3), ScriptParser.parseLine("  solve  \t", 1));
            assertEquals(Op.number("size", 1, 1, 5), ScriptParser.parseLine("size 5", 1));
            assertEquals(Op.number("size", 1, 1, 16), ScriptParser.parseLine("size 016", 1));
            assertEquals(Op.position("place", 1, 1, 3, 7), ScriptParser.parseLine("place 3 7", 1));
            assertEquals(Op.position("remove", 1, 1, 0, 15),
                    ScriptParser.parseLine("remove 0 15", 1));
            assertEquals(Op.number("list", 1, 1, 10), ScriptParser.parseLine("list", 1));
            assertEquals(Op.number("list", 1, 1, 1), ScriptParser.parseLine("list 1", 1));
            assertEquals(Op.number("list", 1, 1, 1000), ScriptParser.parseLine("list 1000", 1));
            assertEquals(Op.position("place", 4, 2, 2, 3),
                    ScriptParser.parseLine("\tplace\t 2 \t 3 ", 4));
        });
        check("unknown command column in code points", () -> {
            try {
                ScriptParser.parseLine("  solv\u00e9", 2);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(3, e.column());
                assertEquals("unknown command 'solv\u00e9'.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("\uAC00 solve", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(1, e.column());
                assertEquals("unknown command '\uAC00'.", e.getMessage());
            }
        });
        check("missing arguments", () -> {
            try {
                ScriptParser.parseLine("size", 2);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(5, e.column());
                assertEquals("size requires an argument.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("place 1", 7);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(7, e.line());
                assertEquals(6, e.column());
                assertEquals("place requires 2 arguments.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("remove   ", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals("remove requires 2 arguments.", e.getMessage());
            }
        });
        check("extra arguments", () -> {
            try {
                ScriptParser.parseLine("solve now", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(7, e.column());
                assertEquals("unexpected argument 'now'.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("place 1 2 3", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(11, e.column());
                assertEquals("unexpected argument '3'.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("list 5 6", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(8, e.column());
                assertEquals("unexpected argument '6'.", e.getMessage());
            }
        });
        check("size validation", () -> {
            String[][] cases = {
                {"x", "invalid size 'x': expected a non-negative integer."},
                {"-1", "invalid size '-1': expected a non-negative integer."},
                {"1.5", "invalid size '1.5': expected a non-negative integer."},
                {"+3", "invalid size '+3': expected a non-negative integer."},
                {"17", "invalid size '17': exceeds 16."},
                {"99999999999999999999",
                    "invalid size '99999999999999999999': exceeds 16."},
                {"0", "invalid size '0': must be at least 1."},
                {"000", "invalid size '000': must be at least 1."},
            };
            for (String[] item : cases) {
                try {
                    ScriptParser.parseLine("  size " + item[0], 1);
                    throw new AssertionError("expected error for " + item[0]);
                } catch (ScriptException e) {
                    assertEquals(1, e.line());
                    assertEquals(8, e.column());
                    assertEquals(item[1], e.getMessage());
                }
            }
        });
        check("index validation", () -> {
            try {
                ScriptParser.parseLine("place 16 0", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(7, e.column());
                assertEquals("invalid row '16': exceeds 15.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("place 0 x", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(9, e.column());
                assertEquals("invalid column 'x': expected a non-negative integer.",
                        e.getMessage());
            }
            try {
                ScriptParser.parseLine("remove -1 0", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(8, e.column());
                assertEquals("invalid row '-1': expected a non-negative integer.",
                        e.getMessage());
            }
            try {
                ScriptParser.parseLine("remove 0 99", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals("invalid column '99': exceeds 15.", e.getMessage());
            }
        });
        check("limit validation", () -> {
            String[][] cases = {
                {"0", "invalid limit '0': must be at least 1."},
                {"1001", "invalid limit '1001': exceeds 1000."},
                {"x", "invalid limit 'x': expected a non-negative integer."},
                {"-5", "invalid limit '-5': expected a non-negative integer."},
            };
            for (String[] item : cases) {
                try {
                    ScriptParser.parseLine("list " + item[0], 1);
                    throw new AssertionError("expected error for " + item[0]);
                } catch (ScriptException e) {
                    assertEquals(6, e.column());
                    assertEquals(item[1], e.getMessage());
                }
            }
        });
        check("unicode column of token", () -> {
            try {
                ScriptParser.parseLine("  list 0", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(8, e.column());
            }
            try {
                ScriptParser.parseLine("\tplace\t0\t\uAC00\uB098", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(10, e.column());
                assertEquals("invalid column '\uAC00\uB098': expected a non-negative integer.",
                        e.getMessage());
            }
        });
        check("whole script and first error stops parse", () -> {
            List<Op> ops = ScriptParser.parse(SourceReader.splitLines(
                    "# hi\nsize 4\n\nplace 0 1\nsolve\nlist\ncount\ndump\nclear\n"));
            assertEquals(7, ops.size());
            assertEquals("size", ops.get(0).kind());
            assertEquals(2, ops.get(0).line());
            assertEquals(10, ops.get(3).number());
            try {
                ScriptParser.parse(SourceReader.splitLines("size 4\nbogus\nsize 99\n"));
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
            }
            assertEquals(0, ScriptParser.parse(List.of()).size());
        });
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("empty script", () -> {
            RunResult result = Engine.execute(List.of());
            assertEquals("", result.output());
            assertEquals(0L, result.operations());
            assertEquals(8, result.boardSize());
            assertEquals(0, result.fixedQueens());
            assertEquals(null, result.lastSolution());
            assertEquals(0L, result.nodesVisited() + result.placements() + result.backtracks()
                    + result.constraintChecks() + result.solutionsFound());
        });
        check("comment and blank only", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    SourceReader.splitLines("# hi\n\n   \n\t# there\n")));
            assertEquals(0L, result.operations());
        });
        check("full session output", () -> {
            String script = "size 4\nsolve\ncount\nlist 2\nplace 0 1\nsolve\ndump\n"
                    + "remove 0 1\nclear\nsolve\n";
            RunResult result = Engine.execute(ScriptParser.parse(
                    SourceReader.splitLines(script)));
            String expected = "[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n"
                    + "2\n[1, 3, 0, 2]\n[2, 0, 3, 1]\n"
                    + "[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n"
                    + "size: 4\nfixed: [(0, 1)]\nboard:\n. Q . .\n. . . .\n. . . .\n. . . .\n"
                    + "[0, 4, 7, 5, 2, 6, 1, 3]\nQ . . . . . . .\n. . . . Q . . .\n"
                    + ". . . . . . . Q\n. . . . . Q . .\n. . Q . . . . .\n. . . . . . Q .\n"
                    + ". Q . . . . . .\n. . . Q . . . .\n";
            assertEquals(expected, result.output());
            assertEquals(10L, result.operations());
            assertEquals(3L, result.solves());
            assertEquals(1L, result.counts());
            assertEquals(1L, result.lists());
            assertEquals(8, result.boardSize());
            assertEquals(0, result.fixedQueens());
            assertEquals("[0, 4, 7, 5, 2, 6, 1, 3]",
                    NQueens.formatSolution(result.lastSolution()));
            assertEquals(7L, result.solutionsFound());
        });
        check("size resets fixed queens and last solution", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    SourceReader.splitLines("size 4\nsolve\nplace 0 1\nsize 6\n")));
            assertEquals(6, result.boardSize());
            assertEquals(0, result.fixedQueens());
            assertEquals(null, result.lastSolution());
            assertEquals(1L, result.solves());
        });
        check("runtime error position", () -> {
            try {
                Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                        "size 4\nplace 0 1\n  place 0 2\n")));
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(3, e.line());
                assertEquals(3, e.column());
                assertEquals("queen at (0, 2) conflicts with fixed queen at (0, 1).",
                        e.getMessage());
            }
        });
        check("runtime error outside board", () -> {
            try {
                Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                        "size 4\nremove 3 4\n")));
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(1, e.column());
                assertEquals("position (3, 4) is outside the 4 x 4 board.", e.getMessage());
            }
        });
        check("runtime error no fixed queen", () -> {
            try {
                Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                        "size 4\nplace 1 2\nremove 1 3\n")));
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(3, e.line());
                assertEquals("no fixed queen at (1, 3).", e.getMessage());
            }
        });
        check("runtime error count limit", () -> {
            try {
                Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                        "size 14\n  count\n")));
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(3, e.column());
                assertEquals("board size 14 exceeds the count limit of 13.", e.getMessage());
            }
        });
        check("count limit does not block solve or list", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                    "size 14\nsolve\nlist 2\n")));
            assertEquals(17, result.output().split("\n").length);
            assertEquals(1L, result.solves());
            assertEquals(1L, result.lists());
        });
        check("syntax error beats runtime error", () -> {
            try {
                Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                        "place 9 0\nbogus\n")));
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(1, e.column());
                assertEquals("unknown command 'bogus'.", e.getMessage());
            }
        });
        check("dump is read-only in engine", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(SourceReader.splitLines(
                    "size 4\nplace 0 1\ndump\n")));
            assertEquals(3L, result.operations());
            assertEquals(0L, result.solves() + result.counts() + result.lists());
            assertEquals(0L, result.nodesVisited());
            assertEquals(1, result.fixedQueens());
        });
    }

    // -- reports ------------------------------------------------------------

    private static RunResult sampleResult(String lastSolution) {
        int[] solution = lastSolution == null ? null : parseSolution(lastSolution);
        return new RunResult(7, 2, 1, 1, 15720, 2056, 1964, 24648, 95, 8, 0, solution, "");
    }

    private static void reportChecks() {
        check("stats padding and rows", () -> {
            String text = Report.renderStats(sampleResult("[0, 4, 7, 5, 2, 6, 1, 3]"));
            List<String> rows = lines(text);
            assertEquals(12, rows.size());
            String[] keys = {"operations", "solves", "counts", "lists", "nodesVisited",
                "placements", "backtracks", "constraintChecks", "solutionsFound", "boardSize",
                "fixedQueens", "lastSolution"};
            for (int index = 0; index < rows.size(); index++) {
                String row = rows.get(index);
                assertEquals(keys[index], row.substring(0, 20).stripTrailing());
                assertEquals("  ", row.substring(20, 22));
            }
            assertEquals("operations            7", rows.get(0));
            assertEquals("counts                1", rows.get(2));
            assertEquals("nodesVisited          15720", rows.get(4));
            assertEquals("constraintChecks      24648", rows.get(7));
            assertEquals("boardSize             8", rows.get(9));
            assertEquals("lastSolution          [0, 4, 7, 5, 2, 6, 1, 3]", rows.get(11));
        });
        check("stats last solution dash", () -> {
            String text = Report.renderStats(sampleResult(null));
            assertTrue(text.endsWith("lastSolution          -\n"), text);
        });
        check("json layout", () -> {
            String text = Report.renderJson(new RunResult(1, 1, 1, 1, 15720, 2056, 1964,
                    24648, 95, 8, 0, new int[] {1, 3, 0, 2}, ""));
            assertEquals("{\n"
                    + "  \"operations\": 1,\n"
                    + "  \"solves\": 1,\n"
                    + "  \"counts\": 1,\n"
                    + "  \"lists\": 1,\n"
                    + "  \"nodesVisited\": 15720,\n"
                    + "  \"placements\": 2056,\n"
                    + "  \"backtracks\": 1964,\n"
                    + "  \"constraintChecks\": 24648,\n"
                    + "  \"solutionsFound\": 95,\n"
                    + "  \"boardSize\": 8,\n"
                    + "  \"fixedQueens\": 0,\n"
                    + "  \"lastSolution\": [1, 3, 0, 2]\n"
                    + "}\n", text);
        });
        check("json null last solution", () -> {
            String text = Report.renderJson(sampleResult(null));
            assertTrue(text.contains("  \"lastSolution\": null\n"), text);
        });
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "json off");
            assertFalse(options.asStats(), "stats off");
            assertFalse(options.wantHelp(), "help off");
        });
        check("flags and double dash", () -> {
            assertEquals(true, Cli.parseArgs(new String[] {"--json"}).asJson());
            assertEquals(true, Cli.parseArgs(new String[] {"--stats"}).asStats());
            Cli.Options after = Cli.parseArgs(new String[] {"script.nq", "--stats"});
            assertEquals("script.nq", after.file());
            assertEquals(true, after.asStats());
            Cli.Options literal = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", literal.file());
            assertEquals(false, literal.asStats());
            assertEquals("-", Cli.parseArgs(new String[] {"-"}).file());
            assertEquals(true, Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp());
        });
        check("usage errors", () -> {
            assertThrowsMessage("unknown option '--bogus'.", () ->
                    Cli.parseArgs(new String[] {"--bogus"}));
            assertThrowsMessage("unknown option '-v'.", () ->
                    Cli.parseArgs(new String[] {"-v"}));
            assertThrowsMessage("expected at most one input file, got 2.", () ->
                    Cli.parseArgs(new String[] {"a.nq", "b.nq"}));
            assertThrowsMessage("options '--json' and '--stats' cannot be used together.", () ->
                    Cli.parseArgs(new String[] {"--json", "--stats"}));
            assertThrowsMessage("unknown option '--bogus'.", () ->
                    Cli.parseArgs(new String[] {"--help", "--bogus"}));
        });
        check("help output", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
            assertEquals(Cli.USAGE, cli("-h").out());
            assertEquals(Cli.USAGE, cli("a", "b", "--json", "--stats", "--help").out());
        });
        check("usage error output", () -> {
            CliResult result = cli("--bogus");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'nqueensops --help' for more information.\n", result.err());
        });
    }

    private static void cliRunChecks() {
        check("stdin run", () -> {
            CliResult result = cliScript("size 4\nsolve\n");
            assertEquals(0, result.status());
            assertEquals("[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n", result.out());
            assertEquals("", result.err());
        });
        check("stdin dash", () -> {
            CliResult result = cli(new String[] {"-"}, "size 4\ncount\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("2\n", result.out());
        });
        check("empty stdin", () -> {
            CliResult result = cliScript("");
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
        check("stats run", () -> {
            CliResult result = cli(new String[] {"--stats"}, "size 4\nsolve\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("operations            2\n"), result.out());
            assertTrue(result.out().contains("solves                1\n"), result.out());
            assertTrue(result.out().contains("lastSolution          [1, 3, 0, 2]\n"),
                    result.out());
        });
        check("json run", () -> {
            CliResult result = cli(new String[] {"--json"}, "size 4\nsolve\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("{\n  \"operations\": 2,\n"), result.out());
            assertTrue(result.out().contains("  \"lastSolution\": [1, 3, 0, 2]\n"), result.out());
        });
        check("script error output", () -> {
            CliResult result = cliScript("size 4\nsolve\nplace 9 0\n");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals(stringError(3, 1, "position (9, 0) is outside the 4 x 4 board."),
                    result.err());
        });
        check("syntax error output", () -> {
            CliResult result = cliScript("size 17\n");
            assertEquals(2, result.status());
            assertEquals(stringError(1, 6, "invalid size '17': exceeds 16."), result.err());
        });
        check("stats of empty script", () -> {
            CliResult result = cli("--stats");
            assertEquals(0, result.status());
            assertEquals("operations            0\n"
                    + "solves                0\n"
                    + "counts                0\n"
                    + "lists                 0\n"
                    + "nodesVisited          0\n"
                    + "placements            0\n"
                    + "backtracks            0\n"
                    + "constraintChecks      0\n"
                    + "solutionsFound        0\n"
                    + "boardSize             8\n"
                    + "fixedQueens           0\n"
                    + "lastSolution          -\n", result.out());
        });
    }

    private static void cliInputChecks() {
        check("invalid UTF-8 stdin", () -> {
            byte[] script = {'s', 'i', 'z', 'e', ' ', '4', '\n', (byte) 0xFF, '\n'};
            CliResult result = cli(new String[0], script);
            assertEquals(3, result.status());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 7).\n", result.err());
        });
        check("BOM and CRLF", () -> {
            byte[] script = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 's', 'i', 'z', 'e', ' ',
                '4', '\r', '\n', 'c', 'o', 'u', 'n', 't', '\r', '\n'};
            CliResult result = cli(new String[0], script);
            assertEquals(0, result.status());
            assertEquals("2\n", result.out());
        });
        check("missing file", () -> {
            CliResult result = cli("/nonexistent/definitely-missing.nq");
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith(
                    "Error: cannot read '/nonexistent/definitely-missing.nq': "), result.err());
        });
        check("file run", () -> {
            Path path = write("script.nq", "size 5\nsolve\ncount\n"
                    .getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("[0, 2, 4, 1, 3]", lines(result.out()).get(0));
            assertEquals("10", lines(result.out()).get(lines(result.out()).size() - 1));
        });
        check("file error names file", () -> {
            Path path = write("bad.nq", "size 4\nbogus\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(2, result.status());
            assertEquals(scriptError(path.toString(), 2, 1, "unknown command 'bogus'."),
                    result.err());
        });
        check("directory as input", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    result.err());
        });
    }
}
