import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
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
 * Day 20 — tests for the Sudoku solver (iterative backtracking, boolean
 * tables, givens, counters), the script parser, the engine, the two reports
 * and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out SudokuOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class SudokuOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private static final String EASY =
            "530070000600195000098000060800060003400803001700020006060000280000419005000080079";
    private static final String HARD1 =
            "009748000700000000020109000007000240064010590098000300000803020000000006000275900";
    private static final String HARD2 =
            "800000000003600000070090200050007000000045700000100030001000068008500010090000400";
    private static final String UNSAT =
            "054678912672195348198342567809761423426853791713924856961537284287419635345286179";
    private static final String MULTI2 =
            "534008912672195348198342567859001423426853791713924856961537284287419635345286179";
    private static final String SOLVED =
            "534678912672195348198342567859761423426853791713924856961537284287419635345286179";
    private static final String SOLVED_HARD1 =
            "519748632783652419426139875357986241264317598198524367975863124832491756641275983";
    private static final String SOLVED_HARD2 =
            "812753649943682175675491283154237896369845721287169534521974368438526917796318452";
    private static final String EMPTY_SOLUTION =
            "123456789456789123789123456214365897365897214897214365531642978642978531978531642";
    private static final String SOLVED_GRID =
            "+-------+-------+-------+\n"
            + "| 5 3 4 | 6 7 8 | 9 1 2 |\n"
            + "| 6 7 2 | 1 9 5 | 3 4 8 |\n"
            + "| 1 9 8 | 3 4 2 | 5 6 7 |\n"
            + "+-------+-------+-------+\n"
            + "| 8 5 9 | 7 6 1 | 4 2 3 |\n"
            + "| 4 2 6 | 8 5 3 | 7 9 1 |\n"
            + "| 7 1 3 | 9 2 4 | 8 5 6 |\n"
            + "+-------+-------+-------+\n"
            + "| 9 6 1 | 5 3 7 | 2 8 4 |\n"
            + "| 2 8 7 | 4 1 9 | 6 3 5 |\n"
            + "| 3 4 5 | 2 8 6 | 1 7 9 |\n"
            + "+-------+-------+-------+\n";

    private SudokuOpsTest() {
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
        tempDir = Files.createTempDirectory("sudokuops-test-");
        helperChecks();
        solverChecks();
        candidatesChecks();
        solveChecks();
        countChecks();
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

    private static CliResult cliText(String script) {
        return cli(new String[0], script.getBytes(StandardCharsets.UTF_8));
    }

    private static Path write(String name, byte[] bytes) throws Exception {
        Path path = tempDir.resolve(name);
        Files.write(path, bytes);
        return path;
    }

    private static String scriptError(String name, int line, int column, String message) {
        return "Error: " + name + ": line " + line + ", column " + column + ": " + message + "\n";
    }

    private static int[] digitsOf(String puzzle) {
        int[] digits = new int[puzzle.length()];
        for (int index = 0; index < puzzle.length(); index++) {
            char c = puzzle.charAt(index);
            digits[index] = (c == '0' || c == '.') ? 0 : c - '0';
        }
        return digits;
    }

    private static Sudoku solverFor(String puzzle) throws Exception {
        Sudoku solver = new Sudoku();
        solver.loadPuzzle(digitsOf(puzzle));
        return solver;
    }

    private static boolean isValidSolution(int[] board, int[] givens) {
        if (board.length != 81) {
            return false;
        }
        for (int value : board) {
            if (value < 1 || value > 9) {
                return false;
            }
        }
        if (givens != null) {
            for (int index = 0; index < 81; index++) {
                if (givens[index] != 0 && givens[index] != board[index]) {
                    return false;
                }
            }
        }
        for (int row = 0; row < 9; row++) {
            boolean[] seen = new boolean[10];
            for (int col = 0; col < 9; col++) {
                int value = board[row * 9 + col];
                if (seen[value]) {
                    return false;
                }
                seen[value] = true;
            }
        }
        for (int col = 0; col < 9; col++) {
            boolean[] seen = new boolean[10];
            for (int row = 0; row < 9; row++) {
                int value = board[row * 9 + col];
                if (seen[value]) {
                    return false;
                }
                seen[value] = true;
            }
        }
        for (int box = 0; box < 9; box++) {
            boolean[] seen = new boolean[10];
            int baseRow = (box / 3) * 3;
            int baseCol = (box % 3) * 3;
            for (int dr = 0; dr < 3; dr++) {
                for (int dc = 0; dc < 3; dc++) {
                    int value = board[(baseRow + dr) * 9 + baseCol + dc];
                    if (seen[value]) {
                        return false;
                    }
                    seen[value] = true;
                }
            }
        }
        return true;
    }

    /** Counter snapshot of the independent recursive reference solver. */
    private record RefResult(int[] first, int found, boolean capped, long nodes,
            long placements, long backtracks, long checks) {
    }

    /** Recursive reference solver with the same deterministic counter rules. */
    private static RefResult recursiveReference(int[] givens, int limit) {
        boolean[][] rowUsed = new boolean[9][10];
        boolean[][] colUsed = new boolean[9][10];
        boolean[][] boxUsed = new boolean[9][10];
        int[] cellRow = new int[81];
        int[] cellCol = new int[81];
        int[] cellBox = new int[81];
        int countCells = 0;
        for (int index = 0; index < 81; index++) {
            int value = givens[index];
            int row = index / 9;
            int col = index % 9;
            int box = (row / 3) * 3 + col / 3;
            if (value == 0) {
                cellRow[countCells] = row;
                cellCol[countCells] = col;
                cellBox[countCells] = box;
                countCells++;
            } else {
                rowUsed[row][value] = true;
                colUsed[col][value] = true;
                boxUsed[box][value] = true;
            }
        }
        long[] counters = new long[4]; // nodes, placements, backtracks, checks
        int[] state = new int[3]; // found, capped, solved
        int[] chosen = new int[countCells];
        int[][] firstBox = new int[1][];
        if (countCells == 0) {
            boolean capped = limit > 0 && 1 >= limit;
            return new RefResult(givens.clone(), 1, capped, 0, 0, 0, 0);
        }
        fillReference(givens, 0, countCells, cellRow, cellCol, cellBox, rowUsed, colUsed,
                boxUsed, chosen, limit, counters, state, firstBox);
        return new RefResult(firstBox[0], state[0], state[1] != 0, counters[0], counters[1],
                counters[2], counters[3]);
    }

    private static boolean fillReference(int[] givens, int cell, int countCells, int[] cellRow,
            int[] cellCol, int[] cellBox, boolean[][] rowUsed, boolean[][] colUsed,
            boolean[][] boxUsed, int[] chosen, int limit, long[] counters, int[] state,
            int[][] firstBox) {
        if (cell == countCells) {
            state[0]++;
            if (firstBox[0] == null) {
                int[] board = givens.clone();
                for (int index = 0; index < countCells; index++) {
                    board[cellRow[index] * 9 + cellCol[index]] = chosen[index];
                }
                firstBox[0] = board;
            }
            state[2]++;
            if (limit > 0 && state[0] >= limit) {
                state[1] = 1;
                return true;
            }
            return false;
        }
        int row = cellRow[cell];
        int col = cellCol[cell];
        int box = cellBox[cell];
        for (int digit = 1; digit <= 9; digit++) {
            counters[0]++;
            counters[3]++;
            if (rowUsed[row][digit]) {
                continue;
            }
            counters[3]++;
            if (colUsed[col][digit]) {
                continue;
            }
            counters[3]++;
            if (boxUsed[box][digit]) {
                continue;
            }
            rowUsed[row][digit] = true;
            colUsed[col][digit] = true;
            boxUsed[box][digit] = true;
            chosen[cell] = digit;
            counters[1]++;
            boolean stop = fillReference(givens, cell + 1, countCells, cellRow, cellCol, cellBox,
                    rowUsed, colUsed, boxUsed, chosen, limit, counters, state, firstBox);
            rowUsed[row][digit] = false;
            colUsed[col][digit] = false;
            boxUsed[box][digit] = false;
            chosen[cell] = 0;
            if (stop) {
                return true;
            }
        }
        if (cell > 0) {
            counters[2]++;
        }
        return false;
    }

    private static int[] randomSolution(Random rng) {
        int[][] base = new int[9][9];
        for (int row = 0; row < 9; row++) {
            for (int col = 0; col < 9; col++) {
                base[row][col] = ((row * 3 + row / 3 + col) % 9) + 1;
            }
        }
        int[] digits = new int[9];
        for (int i = 0; i < 9; i++) {
            digits[i] = i + 1;
        }
        shuffle(digits, rng);
        int[][] grid = new int[9][9];
        for (int row = 0; row < 9; row++) {
            for (int col = 0; col < 9; col++) {
                grid[row][col] = digits[base[row][col] - 1];
            }
        }
        int[] bands = {0, 1, 2};
        shuffle(bands, rng);
        int[] rowOrder = new int[9];
        for (int b = 0; b < 3; b++) {
            int[] rows = {bands[b] * 3, bands[b] * 3 + 1, bands[b] * 3 + 2};
            shuffle(rows, rng);
            for (int i = 0; i < 3; i++) {
                rowOrder[b * 3 + i] = rows[i];
            }
        }
        int[] stacks = {0, 1, 2};
        shuffle(stacks, rng);
        int[] colOrder = new int[9];
        for (int s = 0; s < 3; s++) {
            int[] cols = {stacks[s] * 3, stacks[s] * 3 + 1, stacks[s] * 3 + 2};
            shuffle(cols, rng);
            for (int i = 0; i < 3; i++) {
                colOrder[s * 3 + i] = cols[i];
            }
        }
        int[] result = new int[81];
        for (int row = 0; row < 9; row++) {
            for (int col = 0; col < 9; col++) {
                result[row * 9 + col] = grid[rowOrder[row]][colOrder[col]];
            }
        }
        return result;
    }

    private static void shuffle(int[] values, Random rng) {
        for (int i = values.length - 1; i > 0; i--) {
            int j = rng.nextInt(i + 1);
            int temp = values[i];
            values[i] = values[j];
            values[j] = temp;
        }
    }

    private static void reportResults() {
        if (!failures.isEmpty()) {
            System.err.println("FAILED " + failures.size() + " of " + (passed + failures.size())
                    + " checks:");
            for (String failure : failures) {
                System.err.println("  - " + failure);
            }
            System.exit(1);
        }
        System.out.println("All " + passed + " checks passed.");
    }

    // -- helpers ------------------------------------------------------------

    private static void helperChecks() {
        check("grid constants", () -> {
            assertEquals(9, Sudoku.GRID);
            assertEquals(81, Sudoku.CELL_COUNT);
            assertEquals(9, Sudoku.BOX_COUNT);
            assertEquals(1000, Sudoku.DEFAULT_COUNT_LIMIT);
            assertEquals(10000, Sudoku.MAX_COUNT_LIMIT);
        });
        check("boxIndex", () -> {
            assertEquals(0, Sudoku.boxIndex(0, 0));
            assertEquals(0, Sudoku.boxIndex(0, 2));
            assertEquals(1, Sudoku.boxIndex(0, 3));
            assertEquals(3, Sudoku.boxIndex(3, 0));
            assertEquals(4, Sudoku.boxIndex(4, 5));
            assertEquals(8, Sudoku.boxIndex(6, 7));
            assertEquals(8, Sudoku.boxIndex(8, 8));
        });
        check("formatGrid empty", () -> {
            List<String> grid = Sudoku.formatGrid(new int[81]);
            assertEquals(13, grid.size());
            assertEquals("+-------+-------+-------+", grid.get(0));
            assertEquals("| . . . | . . . | . . . |", grid.get(1));
            assertEquals("+-------+-------+-------+", grid.get(4));
            assertEquals("+-------+-------+-------+", grid.get(12));
        });
        check("formatGrid solved", () -> {
            assertEquals(Arrays.asList(SOLVED_GRID.split("\n")),
                    Sudoku.formatGrid(digitsOf(SOLVED)));
        });
        check("formatSolution", () -> {
            assertEquals(SOLVED, Sudoku.formatSolution(digitsOf(SOLVED)));
        });
        check("formatCandidates", () -> {
            assertEquals("[]", Engine.formatCandidates(new int[0]));
            assertEquals("[5]", Engine.formatCandidates(new int[] {5}));
            assertEquals("[1, 3, 7]", Engine.formatCandidates(new int[] {1, 3, 7}));
        });
    }

    // -- solver -------------------------------------------------------------

    private static void solverChecks() {
        check("defaults", () -> {
            Sudoku solver = new Sudoku();
            assertEquals(0, solver.givenCount());
            assertEquals(81, solver.emptyCells());
            assertEquals(null, solver.lastSolution());
            assertEquals(0L, solver.solves());
            assertEquals(0L, solver.counts());
            assertEquals(0L, solver.nodesVisited());
            assertEquals(0L, solver.placements());
            assertEquals(0L, solver.backtracks());
            assertEquals(0L, solver.constraintChecks());
            assertEquals(0L, solver.solutionsFound());
        });
        check("set and unset", () -> {
            Sudoku solver = new Sudoku();
            solver.setCell(0, 0, 5);
            solver.setCell(4, 7, 9);
            assertEquals(2, solver.givenCount());
            assertEquals(79, solver.emptyCells());
            solver.unsetCell(0, 0);
            assertEquals(1, solver.givenCount());
            assertThrowsMessage("no given at (0, 0).", () -> solver.unsetCell(0, 0));
        });
        check("duplicate given rejected", () -> {
            Sudoku solver = new Sudoku();
            solver.setCell(2, 3, 7);
            assertThrowsMessage("a given is already set at (2, 3).",
                    () -> solver.setCell(2, 3, 7));
            assertThrowsMessage("a given is already set at (2, 3).",
                    () -> solver.setCell(2, 3, 1));
            assertEquals(1, solver.givenCount());
        });
        check("set conflicts row col box", () -> {
            Sudoku solver = new Sudoku();
            solver.setCell(0, 0, 5);
            assertThrowsMessage("given at (0, 8) conflicts with given at (0, 0).",
                    () -> solver.setCell(0, 8, 5));
            assertThrowsMessage("given at (8, 0) conflicts with given at (0, 0).",
                    () -> solver.setCell(8, 0, 5));
            assertThrowsMessage("given at (1, 1) conflicts with given at (0, 0).",
                    () -> solver.setCell(1, 1, 5));
            assertEquals(1, solver.givenCount());
        });
        check("set conflict first in row-major order", () -> {
            Sudoku solver = solverFor(EASY);
            assertThrowsMessage("given at (1, 2) conflicts with given at (0, 0).",
                    () -> solver.setCell(1, 2, 5));
            Sudoku other = new Sudoku();
            other.setCell(1, 5, 4);
            other.setCell(5, 1, 4);
            assertThrowsMessage("given at (5, 5) conflicts with given at (1, 5).",
                    () -> other.setCell(5, 5, 4));
        });
        check("loadPuzzle replaces board", () -> {
            Sudoku solver = new Sudoku();
            solver.setCell(0, 0, 1);
            solver.loadPuzzle(digitsOf(EASY));
            assertEquals(30, solver.givenCount());
            assertEquals(51, solver.emptyCells());
            assertEquals(5, solver.givenValue(0, 0));
        });
        check("loadPuzzle conflict is atomic", () -> {
            Sudoku solver = new Sudoku();
            solver.setCell(0, 0, 1);
            int[] bad = digitsOf(EASY);
            bad[8] = 5;
            assertThrowsMessage("given at (0, 8) conflicts with given at (0, 0).",
                    () -> solver.loadPuzzle(bad));
            assertEquals(1, solver.givenCount());
            int[] badBox = new int[81];
            badBox[0] = 7;
            badBox[11] = 7;
            assertThrowsMessage("given at (1, 2) conflicts with given at (0, 0).",
                    () -> solver.loadPuzzle(badBox));
            int[] badCol = new int[81];
            badCol[0] = 7;
            badCol[72] = 7;
            assertThrowsMessage("given at (8, 0) conflicts with given at (0, 0).",
                    () -> solver.loadPuzzle(badCol));
        });
        check("clear keeps counters", () -> {
            Sudoku solver = solverFor(EASY);
            solver.solve();
            long before = solver.nodesVisited();
            solver.clear();
            assertEquals(0, solver.givenCount());
            assertEquals(null, solver.lastSolution());
            assertEquals(before, solver.nodesVisited());
            assertEquals(1L, solver.solves());
        });
        check("dump lines", () -> {
            Sudoku solver = solverFor(EASY);
            List<String> dump = solver.dumpLines();
            assertEquals(16, dump.size());
            assertEquals("givens: 30", dump.get(0));
            assertEquals("empty: 51", dump.get(1));
            assertEquals("board:", dump.get(2));
            assertEquals("+-------+-------+-------+", dump.get(3));
            assertEquals("| 5 3 . | . 7 . | . . . |", dump.get(4));
            assertEquals("+-------+-------+-------+", dump.get(15));
        });
    }

    private static void candidatesChecks() {
        check("empty board candidates", () -> {
            Sudoku solver = new Sudoku();
            assertEquals("[1, 2, 3, 4, 5, 6, 7, 8, 9]",
                    Engine.formatCandidates(solver.candidates(0, 0)));
            assertEquals("[1, 2, 3, 4, 5, 6, 7, 8, 9]",
                    Engine.formatCandidates(solver.candidates(8, 8)));
        });
        check("given cell reports itself", () -> {
            Sudoku solver = solverFor(EASY);
            assertEquals(5, solver.candidates(0, 0)[0]);
            assertEquals(1, solver.candidates(0, 0).length);
            assertEquals("[8]", Engine.formatCandidates(solver.candidates(8, 4)));
        });
        check("easy candidates", () -> {
            Sudoku solver = solverFor(EASY);
            assertEquals("[1, 2, 4]", Engine.formatCandidates(solver.candidates(0, 2)));
            assertEquals("[2, 6]", Engine.formatCandidates(solver.candidates(0, 3)));
            assertEquals("[4]", Engine.formatCandidates(solver.candidates(4, 0)));
        });
        check("no candidates", () -> {
            Sudoku solver = solverFor(UNSAT);
            assertEquals("[]", Engine.formatCandidates(solver.candidates(0, 0)));
        });
        check("single candidate", () -> {
            int[] board = digitsOf(SOLVED);
            board[0] = 0;
            Sudoku solver = new Sudoku();
            solver.loadPuzzle(board);
            assertEquals("[5]", Engine.formatCandidates(solver.candidates(0, 0)));
        });
        check("candidates is read only", () -> {
            Sudoku solver = solverFor(EASY);
            solver.candidates(0, 2);
            assertEquals(0L, solver.nodesVisited());
            assertEquals(0L, solver.constraintChecks());
            assertEquals(0L, solver.solves());
        });
        check("candidates after set and unset", () -> {
            Sudoku solver = new Sudoku();
            solver.setCell(0, 0, 1);
            assertEquals("[2, 3, 4, 5, 6, 7, 8, 9]",
                    Engine.formatCandidates(solver.candidates(0, 1)));
            assertEquals("[2, 3, 4, 5, 6, 7, 8, 9]",
                    Engine.formatCandidates(solver.candidates(1, 1)));
            solver.unsetCell(0, 0);
            assertEquals("[1, 2, 3, 4, 5, 6, 7, 8, 9]",
                    Engine.formatCandidates(solver.candidates(0, 1)));
        });
    }

    private static void solveChecks() {
        check("solve easy", () -> {
            Sudoku solver = solverFor(EASY);
            List<String> lines = solver.solve();
            assertEquals(Arrays.asList(SOLVED_GRID.split("\n")), lines);
            assertEquals(SOLVED, solver.lastSolution());
            assertEquals(1L, solver.solves());
            assertEquals(0L, solver.counts());
            assertEquals(1L, solver.solutionsFound());
        });
        check("solve hard1", () -> {
            Sudoku solver = solverFor(HARD1);
            solver.solve();
            assertEquals(SOLVED_HARD1, solver.lastSolution());
            assertTrue(isValidSolution(digitsOf(SOLVED_HARD1), digitsOf(HARD1)),
                    "hard1 solution invalid");
            assertEquals(121524L, solver.nodesVisited());
        });
        check("solve hard2", () -> {
            Sudoku solver = solverFor(HARD2);
            solver.solve();
            assertEquals(SOLVED_HARD2, solver.lastSolution());
            assertTrue(isValidSolution(digitsOf(SOLVED_HARD2), digitsOf(HARD2)),
                    "hard2 solution invalid");
            assertEquals(445778L, solver.nodesVisited());
        });
        check("solve empty is lexicographically smallest", () -> {
            Sudoku solver = new Sudoku();
            solver.solve();
            assertEquals(EMPTY_SOLUTION, solver.lastSolution());
            assertTrue(isValidSolution(digitsOf(EMPTY_SOLUTION), null), "empty solution invalid");
            assertEquals(1L, solver.solutionsFound());
            assertTrue(solver.nodesVisited() <= solver.constraintChecks(),
                    "nodes <= checks");
            assertTrue(solver.constraintChecks() <= 3 * solver.nodesVisited(),
                    "checks <= 3 * nodes");
        });
        check("unsatisfiable", () -> {
            Sudoku solver = solverFor(UNSAT);
            assertEquals(List.of("no solution."), solver.solve());
            assertEquals(null, solver.lastSolution());
            assertEquals(1L, solver.solves());
            assertEquals(0L, solver.solutionsFound());
            assertEquals(9L, solver.nodesVisited());
            assertEquals(0L, solver.placements());
            assertEquals(0L, solver.backtracks());
            assertEquals(10L, solver.constraintChecks());
        });
        check("completed board", () -> {
            Sudoku solver = solverFor(SOLVED);
            assertEquals(Arrays.asList(SOLVED_GRID.split("\n")), solver.solve());
            assertEquals(SOLVED, solver.lastSolution());
            assertEquals(0L, solver.nodesVisited());
            assertEquals(0L, solver.placements());
            assertEquals(0L, solver.backtracks());
            assertEquals(0L, solver.constraintChecks());
            assertEquals(1L, solver.solutionsFound());
        });
        check("completed board count", () -> {
            Sudoku solver = solverFor(SOLVED);
            assertEquals(List.of("1 (exact)"), solver.count(1000));
            assertEquals(List.of("1 (capped)"), solver.count(1));
            assertEquals(2L, solver.counts());
            assertEquals(2L, solver.solutionsFound());
        });
        check("multi-solution first solution", () -> {
            Sudoku solver = solverFor(MULTI2);
            solver.solve();
            assertEquals(SOLVED, solver.lastSolution());
            assertEquals(26L, solver.nodesVisited());
        });
        check("no solution clears lastSolution", () -> {
            Sudoku solver = solverFor(EASY);
            solver.solve();
            assertTrue(solver.lastSolution() != null, "expected a solution");
            solver.loadPuzzle(digitsOf(UNSAT));
            assertEquals(null, solver.lastSolution());
            solver.solve();
            assertEquals(null, solver.lastSolution());
        });
        check("board change resets lastSolution", () -> {
            Sudoku solver = solverFor(EASY);
            solver.solve();
            solver.setCell(0, 2, 4);
            assertEquals(null, solver.lastSolution());
            solver.solve();
            assertTrue(solver.lastSolution() != null, "expected solution after set");
            solver.unsetCell(0, 2);
            assertEquals(null, solver.lastSolution());
            solver.solve();
            solver.clear();
            assertEquals(null, solver.lastSolution());
            solver.solve();
            assertTrue(solver.lastSolution() != null, "expected solution after clear");
            solver.loadPuzzle(digitsOf(EASY));
            assertEquals(null, solver.lastSolution());
        });
        check("counters are cumulative", () -> {
            Sudoku solver = solverFor(EASY);
            solver.solve();
            long first = solver.nodesVisited();
            solver.count(1000);
            assertTrue(solver.nodesVisited() > first, "nodes must grow");
            assertEquals(1L, solver.solves());
            assertEquals(1L, solver.counts());
            assertEquals(2L, solver.solutionsFound());
        });
        check("clear and reuse", () -> {
            Sudoku solver = solverFor(EASY);
            solver.solve();
            solver.clear();
            solver.setCell(0, 0, 1);
            solver.solve();
            assertTrue(isValidSolution(digitsOf(solver.lastSolution()), solver.givensCopy()),
                    "reused solution invalid");
            assertEquals(2L, solver.solves());
        });
    }

    private static void countChecks() {
        check("count easy exact", () -> {
            Sudoku solver = solverFor(EASY);
            assertEquals(List.of("1 (exact)"), solver.count(Sudoku.DEFAULT_COUNT_LIMIT));
            assertEquals(1L, solver.solutionsFound());
            assertEquals(41679L, solver.nodesVisited());
        });
        check("count unsat", () -> {
            Sudoku solver = solverFor(UNSAT);
            assertEquals(List.of("0 (exact)"), solver.count(1000));
            assertEquals(0L, solver.solutionsFound());
            assertEquals(1L, solver.counts());
        });
        check("count multi2 exact and capped", () -> {
            Sudoku solver = solverFor(MULTI2);
            assertEquals(List.of("2 (exact)"), solver.count(100));
            assertEquals(2L, solver.solutionsFound());
            Sudoku one = solverFor(MULTI2);
            assertEquals(List.of("1 (capped)"), one.count(1));
            assertEquals(1L, one.solutionsFound());
            Sudoku two = solverFor(MULTI2);
            assertEquals(List.of("2 (capped)"), two.count(2));
            assertEquals(2L, two.solutionsFound());
            Sudoku three = solverFor(MULTI2);
            assertEquals(List.of("2 (exact)"), three.count(3));
            assertTrue(one.nodesVisited() < three.nodesVisited(), "cap stops the search");
        });
        check("count empty grid capped", () -> {
            Sudoku solver = new Sudoku();
            assertEquals(List.of("5 (capped)"), solver.count(5));
            assertEquals(5L, solver.solutionsFound());
            assertEquals(0L, solver.solves());
            assertEquals(1L, solver.counts());
            assertEquals(null, solver.lastSolution());
            assertTrue(solver.nodesVisited() <= solver.constraintChecks(), "nodes <= checks");
            assertTrue(solver.constraintChecks() <= 3 * solver.nodesVisited(),
                    "checks <= 3 * nodes");
        });
        check("count default limit is 1000", () -> {
            Sudoku solver = new Sudoku();
            assertEquals(List.of("1000 (capped)"), solver.count(Sudoku.DEFAULT_COUNT_LIMIT));
            assertEquals(1000L, solver.solutionsFound());
        });
    }

    private static void counterChecks() {
        check("easy solve counters", () -> {
            Sudoku solver = solverFor(EASY);
            solver.solve();
            assertEquals(37652L, solver.nodesVisited());
            assertEquals(4208L, solver.placements());
            assertEquals(4157L, solver.backtracks());
            assertEquals(54788L, solver.constraintChecks());
            assertTrue(solver.nodesVisited() <= solver.constraintChecks(), "nodes <= checks");
            assertTrue(solver.constraintChecks() <= 3 * solver.nodesVisited(),
                    "checks <= 3 * nodes");
        });
        check("unsat counters", () -> {
            Sudoku solver = solverFor(UNSAT);
            solver.solve();
            assertEquals(9L, solver.nodesVisited());
            assertEquals(10L, solver.constraintChecks());
        });
        check("hard2 invariant", () -> {
            Sudoku solver = solverFor(HARD2);
            solver.solve();
            assertTrue(solver.nodesVisited() <= solver.constraintChecks(), "nodes <= checks");
            assertTrue(solver.constraintChecks() <= 3 * solver.nodesVisited(),
                    "checks <= 3 * nodes");
            assertEquals(445778L, solver.nodesVisited());
        });
    }

    private static void referenceChecks() {
        check("fixed puzzles parity", () -> {
            String[] puzzles = {EASY, HARD1, UNSAT, MULTI2};
            for (String puzzle : puzzles) {
                int[] givens = digitsOf(puzzle);
                Sudoku solver = solverFor(puzzle);
                solver.solve();
                RefResult ref = recursiveReference(givens, 1);
                assertEquals(ref.first() == null ? null : Sudoku.formatSolution(ref.first()),
                        solver.lastSolution());
                assertEquals(ref.nodes(), solver.nodesVisited());
                assertEquals(ref.placements(), solver.placements());
                assertEquals(ref.backtracks(), solver.backtracks());
                assertEquals(ref.checks(), solver.constraintChecks());
                assertEquals((long) ref.found(), solver.solutionsFound());
                if (ref.first() != null) {
                    assertTrue(isValidSolution(ref.first(), givens), "reference solution invalid");
                }
                Sudoku counter = solverFor(puzzle);
                counter.count(20);
                RefResult refCount = recursiveReference(givens, 20);
                assertEquals(refCount.nodes(), counter.nodesVisited());
                assertEquals(refCount.placements(), counter.placements());
                assertEquals(refCount.backtracks(), counter.backtracks());
                assertEquals(refCount.checks(), counter.constraintChecks());
                assertEquals((long) refCount.found(), counter.solutionsFound());
            }
            int[] almost = digitsOf(SOLVED);
            almost[40] = 0;
            Sudoku solver = new Sudoku();
            solver.loadPuzzle(almost);
            solver.solve();
            RefResult ref = recursiveReference(almost, 1);
            assertEquals(Sudoku.formatSolution(ref.first()), solver.lastSolution());
            assertEquals(ref.nodes(), solver.nodesVisited());
        });
        check("reference counts", () -> {
            RefResult easy = recursiveReference(digitsOf(EASY), 1000);
            assertEquals(1, easy.found());
            assertFalse(easy.capped(), "easy must be exact");
            RefResult unsat = recursiveReference(digitsOf(UNSAT), 1000);
            assertEquals(0, unsat.found());
            RefResult multi = recursiveReference(digitsOf(MULTI2), 1000);
            assertEquals(2, multi.found());
            assertEquals(63L, multi.nodes());
            RefResult empty = recursiveReference(new int[81], 5);
            assertEquals(5, empty.found());
            assertTrue(empty.capped(), "empty count 5 must be capped");
        });
        check("random puzzles parity", () -> {
            Random rng = new Random(20270101L);
            int[] limits = {5, 10, 20};
            for (int trial = 0; trial < 30; trial++) {
                int[] solution = randomSolution(rng);
                assertTrue(isValidSolution(solution, null), "random solution invalid");
                int clueCount = 34 + rng.nextInt(21);
                boolean[] keep = new boolean[81];
                int placed = 0;
                while (placed < clueCount) {
                    int index = rng.nextInt(81);
                    if (!keep[index]) {
                        keep[index] = true;
                        placed++;
                    }
                }
                int[] puzzle = new int[81];
                for (int index = 0; index < 81; index++) {
                    puzzle[index] = keep[index] ? solution[index] : 0;
                }
                Sudoku solver = new Sudoku();
                solver.loadPuzzle(puzzle);
                solver.solve();
                RefResult ref = recursiveReference(puzzle, 1);
                assertEquals(ref.first() == null ? null : Sudoku.formatSolution(ref.first()),
                        solver.lastSolution());
                assertEquals(ref.nodes(), solver.nodesVisited());
                assertEquals(ref.placements(), solver.placements());
                assertEquals(ref.backtracks(), solver.backtracks());
                assertEquals(ref.checks(), solver.constraintChecks());
                int limit = limits[trial % limits.length];
                Sudoku counter = new Sudoku();
                counter.loadPuzzle(puzzle);
                counter.count(limit);
                RefResult refCount = recursiveReference(puzzle, limit);
                assertEquals(refCount.nodes(), counter.nodesVisited());
                assertEquals(refCount.placements(), counter.placements());
                assertEquals(refCount.backtracks(), counter.backtracks());
                assertEquals(refCount.checks(), counter.constraintChecks());
                assertEquals((long) refCount.found(), counter.solutionsFound());
                assertTrue(counter.nodesVisited() <= counter.constraintChecks(), "nodes <= checks");
                assertTrue(counter.constraintChecks() <= 3 * counter.nodesVisited(),
                        "checks <= 3 * nodes");
            }
        });
    }

    // -- source and parser --------------------------------------------------

    private static void sourceChecks() {
        check("decode plain ascii", () -> {
            assertEquals("solve\n", SourceReader.decode("solve\n".getBytes(StandardCharsets.UTF_8),
                    "t"));
        });
        check("decode drops one leading BOM", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 's', 'o', 'l', 'v', 'e'};
            assertEquals("solve", SourceReader.decode(data, "t"));
        });
        check("decode double BOM keeps second", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, (byte) 0xEF, (byte) 0xBB,
                (byte) 0xBF, 'a'};
            assertEquals("\uFEFFa", SourceReader.decode(data, "t"));
        });
        check("invalid utf8 byte offset", () -> {
            byte[] data = {'s', 'o', 'l', 'v', 'e', '\n', (byte) 0xFF};
            assertThrowsMessage("'script.sd' is not valid UTF-8 (byte offset 6).",
                    () -> SourceReader.decode(data, "script.sd"));
        });
        check("overlong and surrogate rejected", () -> {
            assertThrowsMessage("'n' is not valid UTF-8 (byte offset 0).",
                    () -> SourceReader.decode(new byte[] {(byte) 0xC0, (byte) 0xAF}, "n"));
            assertThrowsMessage("'n' is not valid UTF-8 (byte offset 1).",
                    () -> SourceReader.decode(new byte[] {'a', (byte) 0xED, (byte) 0xA0,
                        (byte) 0x80}, "n"));
            assertThrowsMessage("'n' is not valid UTF-8 (byte offset 2).",
                    () -> SourceReader.decode(new byte[] {'a', 'b', (byte) 0xF4, (byte) 0x90,
                        (byte) 0x80, (byte) 0x80}, "n"));
        });
        check("splitLines terminators", () -> {
            assertEquals(List.of("a", "b", "c", "d"), SourceReader.splitLines("a\nb\r\nc\rd"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\n"));
            assertEquals(List.of(), SourceReader.splitLines(""));
            assertEquals(List.of("", ""), SourceReader.splitLines("\n\n"));
            assertEquals(List.of("a", ""), SourceReader.splitLines("a\r\r\n"));
        });
    }

    private static void parserChecks() {
        check("blank and comments", () -> {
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
            assertEquals("solve", ScriptParser.parseLine("solve", 1).kind());
            assertEquals(3, ScriptParser.parseLine("  solve  \t", 1).column());
            Op count = ScriptParser.parseLine("count", 1);
            assertEquals(1000, count.number());
            assertEquals(1, ScriptParser.parseLine("count 1", 1).number());
            assertEquals(10000, ScriptParser.parseLine("count 10000", 1).number());
            assertEquals(50, ScriptParser.parseLine("count 0050", 1).number());
        });
        check("set parse", () -> {
            Op op = ScriptParser.parseLine("set 3 7 5", 1);
            assertEquals("set", op.kind());
            assertEquals(3, op.row());
            assertEquals(7, op.col());
            assertEquals(5, op.value());
            Op spaced = ScriptParser.parseLine("\tset\t 0 \t 8 9 ", 4);
            assertEquals(2, spaced.column());
            assertEquals(0, spaced.row());
            assertEquals(8, spaced.col());
            assertEquals(9, spaced.value());
            Op padded = ScriptParser.parseLine("set 08 00 09", 2);
            assertEquals(8, padded.row());
            assertEquals(0, padded.col());
            assertEquals(9, padded.value());
        });
        check("unset and candidates parse", () -> {
            Op unset = ScriptParser.parseLine("unset 0 8", 1);
            assertEquals(0, unset.row());
            assertEquals(8, unset.col());
            Op cand = ScriptParser.parseLine("candidates 4 4", 2);
            assertEquals(4, cand.row());
            assertEquals(4, cand.col());
        });
        check("puzzle parse", () -> {
            Op op = ScriptParser.parseLine("puzzle " + EASY, 5);
            assertEquals("puzzle", op.kind());
            assertEquals(5, op.line());
            assertEquals(1, op.column());
            assertEquals(81, op.puzzle().length);
            assertEquals(5, op.puzzle()[0]);
            assertEquals(0, op.puzzle()[2]);
            assertEquals(7, op.puzzle()[4]);
            Op dots = ScriptParser.parseLine("puzzle " + ".".repeat(81), 1);
            for (int value : dots.puzzle()) {
                assertEquals(0, value);
            }
            Op zeros = ScriptParser.parseLine("puzzle " + "0".repeat(81), 1);
            for (int value : zeros.puzzle()) {
                assertEquals(0, value);
            }
        });
        check("puzzle length errors", () -> {
            try {
                ScriptParser.parseLine("puzzle", 2);
                throw new AssertionError("expected missing argument");
            } catch (ScriptException e) {
                assertEquals(7, e.column());
                assertEquals("puzzle requires an argument.", e.getMessage());
            }
            for (String token : new String[] {"0".repeat(80), "0".repeat(82)}) {
                try {
                    ScriptParser.parseLine("  puzzle " + token, 2);
                    throw new AssertionError("expected length error");
                } catch (ScriptException e) {
                    assertEquals(2, e.line());
                    assertEquals(10, e.column());
                    assertEquals("invalid puzzle: expected 81 characters, got "
                            + token.length() + ".", e.getMessage());
                }
            }
        });
        check("puzzle invalid character position", () -> {
            char[] bad = EASY.toCharArray();
            bad[7] = 'x';
            try {
                ScriptParser.parseLine("puzzle " + new String(bad), 1);
                throw new AssertionError("expected invalid character");
            } catch (ScriptException e) {
                assertEquals(8, e.column());
                assertEquals("invalid puzzle: unexpected character 'x' at position 8.",
                        e.getMessage());
            }
            char[] hangul = EASY.toCharArray();
            hangul[0] = '\uAC00';
            try {
                ScriptParser.parseLine("puzzle " + new String(hangul), 1);
                throw new AssertionError("expected invalid character");
            } catch (ScriptException e) {
                assertEquals("invalid puzzle: unexpected character '\uAC00' at position 1.",
                        e.getMessage());
            }
            String multibyte = "0".repeat(80) + "\uAC00";
            try {
                ScriptParser.parseLine("puzzle " + multibyte, 1);
                throw new AssertionError("expected invalid character");
            } catch (ScriptException e) {
                assertEquals("invalid puzzle: unexpected character '\uAC00' at position 81.",
                        e.getMessage());
            }
        });
        check("missing and extra arguments", () -> {
            String[][] cases = {
                {"set 1 2", "4", "set requires 3 arguments."},
                {"set 1 2 3 4", "11", "unexpected argument '4'."},
                {"unset 1", "6", "unset requires 2 arguments."},
                {"unset 1 2 3", "11", "unexpected argument '3'."},
                {"candidates 1", "11", "candidates requires 2 arguments."},
                {"candidates 1 2 3", "16", "unexpected argument '3'."},
                {"count 5 6", "9", "unexpected argument '6'."},
                {"solve x", "7", "unexpected argument 'x'."},
            };
            for (String[] item : cases) {
                try {
                    ScriptParser.parseLine(item[0], 1);
                    throw new AssertionError("expected error for " + item[0]);
                } catch (ScriptException e) {
                    assertEquals(Integer.parseInt(item[1]), e.column());
                    assertEquals(item[2], e.getMessage());
                }
            }
        });
        check("unknown command", () -> {
            try {
                ScriptParser.parseLine("  reset 1", 2);
                throw new AssertionError("expected unknown command");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(3, e.column());
                assertEquals("unknown command 'reset'.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("\uAC00\uB098 1", 1);
                throw new AssertionError("expected unknown command");
            } catch (ScriptException e) {
                assertEquals("unknown command '\uAC00\uB098'.", e.getMessage());
            }
        });
        check("number validation", () -> {
            String[][] cases = {
                {"set -1 0 5", "5", "invalid row '-1': expected a non-negative integer."},
                {"set 9 0 5", "5", "invalid row '9': exceeds 8."},
                {"set 0 -1 5", "7", "invalid column '-1': expected a non-negative integer."},
                {"set 0 9 5", "7", "invalid column '9': exceeds 8."},
                {"set 0 0 0", "9", "invalid value '0': must be at least 1."},
                {"set 0 0 10", "9", "invalid value '10': exceeds 9."},
                {"set 0 0 x", "9", "invalid value 'x': expected a non-negative integer."},
                {"unset 9 0", "7", "invalid row '9': exceeds 8."},
                {"candidates 0 9", "14", "invalid column '9': exceeds 8."},
                {"count 0", "7", "invalid limit '0': must be at least 1."},
                {"count 10001", "7", "invalid limit '10001': exceeds 10000."},
                {"count -5", "7", "invalid limit '-5': expected a non-negative integer."},
            };
            for (String[] item : cases) {
                try {
                    ScriptParser.parseLine(item[0], 1);
                    throw new AssertionError("expected error for " + item[0]);
                } catch (ScriptException e) {
                    assertEquals(Integer.parseInt(item[1]), e.column());
                    assertEquals(item[2], e.getMessage());
                }
            }
        });
        check("row checked before column and value", () -> {
            try {
                ScriptParser.parseLine("set 9 9 99", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals("invalid row '9': exceeds 8.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("set 1 9 99", 1);
                throw new AssertionError("expected error");
            } catch (ScriptException e) {
                assertEquals("invalid column '9': exceeds 8.", e.getMessage());
            }
        });
        check("unicode whitespace is not a separator", () -> {
            try {
                ScriptParser.parseLine("  puzzle\u00a0" + EASY, 1);
                throw new AssertionError("expected unknown command");
            } catch (ScriptException e) {
                assertEquals(3, e.column());
                assertEquals("unknown command 'puzzle\u00a0" + EASY + "'.", e.getMessage());
            }
            try {
                ScriptParser.parseLine("solve\u3000count", 1);
                throw new AssertionError("expected unknown command");
            } catch (ScriptException e) {
                assertEquals("unknown command 'solve\u3000count'.", e.getMessage());
            }
        });
        check("parse collects ops and stops on first error", () -> {
            List<Op> ops = ScriptParser.parse(
                    List.of("# comment", "", "clear", "  count 7  ", "solve"));
            assertEquals(3, ops.size());
            assertEquals("clear", ops.get(0).kind());
            assertEquals(7, ops.get(1).number());
            assertEquals(3, ops.get(1).column());
            assertEquals("solve", ops.get(2).kind());
            try {
                ScriptParser.parse(List.of("solve", "clear", "set 0 0 5", "set 0 0 0"));
                throw new AssertionError("expected parse error");
            } catch (ScriptException e) {
                assertEquals(4, e.line());
                assertEquals(9, e.column());
                assertEquals("invalid value '0': must be at least 1.", e.getMessage());
            }
        });
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("empty script", () -> {
            RunResult result = Engine.execute(List.of());
            assertEquals("", result.output());
            assertEquals(0L, result.operations());
            assertEquals(0, result.givenCount());
            assertEquals(81, result.emptyCells());
            assertEquals(null, result.lastSolution());
        });
        check("set unset candidates output", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("set 0 0 5", "unset 0 0", "candidates 0 0")));
            assertEquals("[1, 2, 3, 4, 5, 6, 7, 8, 9]\n", result.output());
            assertEquals(3L, result.operations());
        });
        check("candidates outputs", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("puzzle " + EASY, "candidates 0 0", "candidates 0 2",
                            "candidates 0 3")));
            assertEquals("[5]\n[1, 2, 4]\n[2, 6]\n", result.output());
            assertEquals(30, result.givenCount());
            assertEquals(51, result.emptyCells());
        });
        check("solve easy output", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("puzzle " + EASY, "solve")));
            assertEquals(SOLVED_GRID, result.output());
            assertEquals(2L, result.operations());
            assertEquals(1L, result.solves());
            assertEquals(SOLVED, result.lastSolution());
            assertEquals(1L, result.solutionsFound());
        });
        check("solve no solution", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("puzzle " + UNSAT, "solve")));
            assertEquals("no solution.\n", result.output());
            assertEquals(null, result.lastSolution());
            assertEquals(9L, result.nodesVisited());
        });
        check("count outputs", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("puzzle " + MULTI2, "count", "count 1", "count 3")));
            assertEquals("2 (exact)\n1 (capped)\n2 (exact)\n", result.output());
            assertEquals(3L, result.counts());
            assertEquals(0L, result.solves());
            assertEquals(4L, result.operations());
            assertEquals(5L, result.solutionsFound());
        });
        check("count default limit", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(List.of("count")));
            assertEquals("1000 (capped)\n", result.output());
            assertEquals(1000L, result.solutionsFound());
        });
        check("dump output", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("set 0 0 5", "set 4 7 9", "dump")));
            String[] lines = result.output().split("\n");
            assertEquals("givens: 2", lines[0]);
            assertEquals("empty: 79", lines[1]);
            assertEquals("board:", lines[2]);
            assertEquals("| 5 . . | . . . | . . . |", lines[4]);
            assertEquals("| . . . | . . . | . 9 . |", lines[9]);
            assertEquals("+-------+-------+-------+", lines[15]);
            assertEquals(3L, result.operations());
        });
        check("clear resets lastSolution", () -> {
            RunResult result = Engine.execute(ScriptParser.parse(
                    List.of("puzzle " + EASY, "solve", "clear")));
            assertEquals(3L, result.operations());
            assertEquals(1L, result.solves());
            assertEquals(null, result.lastSolution());
            assertEquals(0, result.givenCount());
            assertEquals(37652L, result.nodesVisited());
        });
        check("board change resets lastSolution", () -> {
            String[] changes = {"set 0 2 4", "unset 0 0", "puzzle " + EASY, "clear"};
            for (String change : changes) {
                RunResult result = Engine.execute(ScriptParser.parse(
                        List.of("puzzle " + EASY, "solve", change)));
                assertEquals(null, result.lastSolution());
                assertEquals(1L, result.solves());
            }
        });
        check("runtime error duplicate", () -> {
            List<Op> ops = ScriptParser.parse(List.of("set 1 2 5", "set 1 2 6", "solve"));
            try {
                Engine.execute(ops);
                throw new AssertionError("expected runtime error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(1, e.column());
                assertEquals("a given is already set at (1, 2).", e.getMessage());
            }
        });
        check("runtime error conflict", () -> {
            List<Op> ops = ScriptParser.parse(List.of("set 0 0 5", "  set 0 8 5"));
            try {
                Engine.execute(ops);
                throw new AssertionError("expected runtime error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(3, e.column());
                assertEquals("given at (0, 8) conflicts with given at (0, 0).", e.getMessage());
            }
        });
        check("runtime error unset missing", () -> {
            List<Op> ops = ScriptParser.parse(List.of("set 0 0 5", "unset 0 1"));
            try {
                Engine.execute(ops);
                throw new AssertionError("expected runtime error");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals(1, e.column());
                assertEquals("no given at (0, 1).", e.getMessage());
            }
        });
        check("runtime error puzzle conflict", () -> {
            char[] bad = EASY.toCharArray();
            bad[8] = '5';
            List<Op> ops = ScriptParser.parse(List.of("puzzle " + new String(bad)));
            try {
                Engine.execute(ops);
                throw new AssertionError("expected runtime error");
            } catch (ScriptException e) {
                assertEquals(1, e.line());
                assertEquals(1, e.column());
                assertEquals("given at (0, 8) conflicts with given at (0, 0).", e.getMessage());
            }
        });
        check("failed run discards partial output", () -> {
            List<Op> ops = ScriptParser.parse(
                    List.of("puzzle " + EASY, "solve", "unset 0 2"));
            try {
                Engine.execute(ops);
                throw new AssertionError("expected runtime error");
            } catch (ScriptException e) {
                assertEquals("no given at (0, 2).", e.getMessage());
            }
        });
        check("unknown op kind", () -> {
            try {
                Engine.execute(List.of(Op.plain("bogus", 3, 2)));
                throw new AssertionError("expected runtime error");
            } catch (ScriptException e) {
                assertEquals(3, e.line());
                assertEquals(2, e.column());
                assertEquals("unknown command 'bogus'.", e.getMessage());
            }
        });
    }

    // -- reports ------------------------------------------------------------

    private static RunResult sampleResult(String lastSolution) {
        return new RunResult(5, 1, 1, 41679, 4631, 4630, 60707, 2, 30, 51, lastSolution, "");
    }

    private static void reportChecks() {
        check("stats rows and padding", () -> {
            String text = Report.renderStats(sampleResult(SOLVED));
            String[] lines = text.split("\n");
            assertEquals(11, lines.length);
            assertEquals("operations            5", lines[0]);
            assertEquals("solves                1", lines[1]);
            assertEquals("counts                1", lines[2]);
            assertEquals("nodesVisited          41679", lines[3]);
            assertEquals("placements            4631", lines[4]);
            assertEquals("backtracks            4630", lines[5]);
            assertEquals("constraintChecks      60707", lines[6]);
            assertEquals("solutionsFound        2", lines[7]);
            assertEquals("givenCount            30", lines[8]);
            assertEquals("emptyCells            51", lines[9]);
            assertEquals("lastSolution          " + SOLVED, lines[10]);
            for (String line : lines) {
                assertEquals("  ", line.substring(20, 22));
                assertFalse(line.substring(0, 20).trim().contains(" "), "key padded with spaces");
            }
            assertEquals(20, Report.KEY_WIDTH);
        });
        check("stats dash when absent", () -> {
            String text = Report.renderStats(sampleResult(null));
            assertTrue(text.endsWith("lastSolution          -\n"), text);
        });
        check("json fields", () -> {
            String text = Report.renderJson(sampleResult(SOLVED));
            assertTrue(text.endsWith("}\n"), text);
            String[] lines = text.split("\n");
            assertEquals("{", lines[0]);
            assertEquals("  \"operations\": 5,", lines[1]);
            assertEquals("  \"nodesVisited\": 41679,", lines[4]);
            assertEquals("  \"givenCount\": 30,", lines[9]);
            assertEquals("  \"lastSolution\": \"" + SOLVED + "\"", lines[11]);
            assertEquals("}", lines[12]);
        });
        check("json null lastSolution", () -> {
            String text = Report.renderJson(sampleResult(null));
            assertTrue(text.contains("  \"lastSolution\": null\n"), text);
        });
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse args defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "json off");
            assertFalse(options.asStats(), "stats off");
            assertFalse(options.wantHelp(), "help off");
        });
        check("parse args flags and order", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.sd", "--stats"});
            assertEquals("script.sd", options.file());
            assertTrue(options.asStats(), "stats on");
            Cli.Options dash = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", dash.file());
            assertFalse(dash.asStats(), "stats off after --");
            assertEquals("-", Cli.parseArgs(new String[] {"-"}).file());
            assertTrue(Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp(), "help wins");
        });
        check("parse args errors", () -> {
            assertThrowsMessage("unknown option '--bogus'.",
                    () -> Cli.parseArgs(new String[] {"--bogus"}));
            assertThrowsMessage("unknown option '-v'.",
                    () -> Cli.parseArgs(new String[] {"-v"}));
            assertThrowsMessage("expected at most one input file, got 2.",
                    () -> Cli.parseArgs(new String[] {"a.sd", "b.sd"}));
            assertThrowsMessage("options '--json' and '--stats' cannot be used together.",
                    () -> Cli.parseArgs(new String[] {"--json", "--stats"}));
        });
        check("help output", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
            CliResult shortHelp = cli("-h");
            assertEquals(0, shortHelp.status());
            assertEquals(Cli.USAGE, shortHelp.out());
        });
        check("usage error output", () -> {
            CliResult result = cli("--bogus");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'sudokuops --help' for more information.\n", result.err());
        });
    }

    private static void cliRunChecks() {
        check("stdin run", () -> {
            CliResult result = cliText("puzzle " + EASY + "\ncandidates 0 2\nsolve\n");
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("[1, 2, 4]\n+-------+-------+-------+\n"),
                    result.out());
            assertTrue(result.out().contains("| 5 3 4 | 6 7 8 | 9 1 2 |\n"), result.out());
            assertEquals("", result.err());
        });
        check("stdin dash", () -> {
            CliResult result = cli(new String[] {"-"}, "set 0 0 5\nunset 0 0\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
        check("empty input", () -> {
            CliResult result = cliText("");
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
        check("stats output", () -> {
            CliResult result = cli(new String[] {"--stats"},
                    ("puzzle " + EASY + "\nsolve\ncount 1\n").getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            List<String> lines = List.of(result.out().split("\n"));
            assertEquals("operations            3", lines.get(0));
            assertEquals("solves                1", lines.get(1));
            assertEquals("counts                1", lines.get(2));
            assertEquals("givenCount            30", lines.get(8));
            assertEquals("emptyCells            51", lines.get(9));
            assertEquals("lastSolution          " + SOLVED, lines.get(10));
            assertEquals("", result.err());
        });
        check("json output", () -> {
            CliResult result = cli(new String[] {"--json"},
                    ("puzzle " + EASY + "\nsolve\n").getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().contains("\"operations\": 2,\n"), result.out());
            assertTrue(result.out().contains("\"lastSolution\": \"" + SOLVED + "\"\n"),
                    result.out());
            assertEquals("", result.err());
        });
        check("BOM CRLF and bare CR", () -> {
            byte[] crlf = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 's', 'e', 't', ' ', '0', ' ',
                '0', ' ', '5', '\r', '\n', 's', 'o', 'l', 'v', 'e', '\r', '\n'};
            CliResult first = cli(new String[] {"--stats"}, crlf);
            assertEquals(0, first.status());
            assertTrue(first.out().contains("givenCount            1\n"), first.out());
            CliResult second = cliText("set 0 0 5\rsolve\r");
            assertEquals(0, second.status());
            assertEquals(0, second.err().length());
        });
        check("script error on stdin", () -> {
            CliResult result = cliText("set 0 0 5\nset 0 0 5\n");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals(scriptError("<stdin>", 2, 1, "a given is already set at (0, 0)."),
                    result.err());
        });
        check("syntax error beats earlier runtime error", () -> {
            CliResult result = cliText("set 0 0 5\nset 0 0 5\nbogus\n");
            assertEquals(2, result.status());
            assertTrue(result.err().contains("line 3, column 1: unknown command 'bogus'."),
                    result.err());
        });
        check("file run", () -> {
            Path path = write("p.sd", ("puzzle " + EASY + "\ncount\n")
                    .getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("1 (exact)\n", result.out());
            assertEquals("", result.err());
        });
        check("file error names file", () -> {
            Path path = write("bad.sd", "solve\nclear x\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(2, result.status());
            assertEquals(scriptError(path.toString(), 2, 7, "unexpected argument 'x'."),
                    result.err());
        });
        check("sample script runs", () -> {
            String sample = Files.readString(Path.of("samples/sample.sd"),
                    StandardCharsets.UTF_8);
            CliResult result = cliText(sample);
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("[1, 2, 4]\n[5]\n+-------"), result.out());
            assertEquals("", result.err());
            CliResult stats = cli(new String[] {"--stats", "samples/sample.sd"});
            assertEquals(0, stats.status());
            assertTrue(stats.out().contains("operations            15\n"), stats.out());
            assertTrue(stats.out().contains("lastSolution          -\n"), stats.out());
        });
    }

    private static void cliInputChecks() {
        check("invalid utf8 exit 3", () -> {
            byte[] data = {'s', 'e', 't', ' ', '0', ' ', '0', ' ', '5', '\n', (byte) 0xFF};
            CliResult result = cli(new String[0], data);
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 10).\n",
                    result.err());
        });
        check("missing file exit 3", () -> {
            CliResult result = cli("/nonexistent/definitely-missing.sd");
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith(
                    "Error: cannot read '/nonexistent/definitely-missing.sd': "), result.err());
        });
        check("directory input exit 3", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    result.err());
        });
    }
}
