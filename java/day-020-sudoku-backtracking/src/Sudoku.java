import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Day 20 — the Sudoku solver: board state, iterative backtracking, counters.
 *
 * <p>The search is a hand-written iterative backtracking walk over an
 * explicit stack of empty-cell frames, so no recursion depth is ever used:
 *
 * <ul>
 *   <li>the board is a standard 9 x 9 Sudoku grid with digits 1..9 and 0 for
 *       an empty cell, rows and columns indexed 0..8;</li>
 *   <li>each cell belongs to one 3 x 3 box: {@code box = (row / 3) * 3 +
 *       col / 3};</li>
 *   <li>the empty cells are collected in row-major order (0,0)..(8,8); for
 *       each empty cell the candidate digits are tried in strictly ascending
 *       order 1..9, so the first solution found is the lexicographically
 *       smallest row-major digit string;</li>
 *   <li>constraints are three plain boolean tables — {@code rowUsed[row][d]},
 *       {@code colUsed[col][d]} and {@code boxUsed[box][d]} — checked in the
 *       deterministic short-circuit order row → column → box, stopping at the
 *       first conflict.</li>
 * </ul>
 *
 * <p>Deterministic counters (identical in Python, Java and C):
 *
 * <ul>
 *   <li>{@code nodesVisited} — one per candidate digit examined, whether
 *       rejected or accepted;</li>
 *   <li>{@code placements} — one per candidate that passed all three checks
 *       and was placed;</li>
 *   <li>{@code backtracks} — one per time an empty cell ran out of digits and
 *       the search stepped back to the previous empty cell (exhausting the
 *       first empty cell is not counted, and the undo right after recording a
 *       solution is not a step back);</li>
 *   <li>{@code constraintChecks} — one per boolean-table lookup: the row
 *       check is always counted, the column check only when the row was free,
 *       and the box check only when both earlier checks passed;</li>
 *   <li>{@code solutionsFound} — one per complete solution reached.</li>
 * </ul>
 */
public final class Sudoku {

    /** Side of the grid: the board is always 9 x 9. */
    public static final int GRID = 9;

    /** Number of cells on the board. */
    public static final int CELL_COUNT = 81;

    /** Number of 3 x 3 boxes. */
    public static final int BOX_COUNT = 9;

    /** Number of solutions {@code count} looks for when no LIMIT is given. */
    public static final int DEFAULT_COUNT_LIMIT = 1000;

    /** Largest LIMIT accepted by {@code count}. */
    public static final int MAX_COUNT_LIMIT = 10000;

    /** Horizontal border of the boxed grid rendering. */
    public static final String BORDER = "+-------+-------+-------+";

    private int[] given = new int[CELL_COUNT];

    // Cumulative counters (kept across set / unset / puzzle / clear).
    private long solves;
    private long counts;
    private long nodesVisited;
    private long placements;
    private long backtracks;
    private long constraintChecks;
    private long solutionsFound;

    /** Compact 81-digit solution printed by the last successful solve, or null. */
    private String lastSolution;

    /** Returns the 0..8 index of the 3 x 3 box holding (row, col). */
    public static int boxIndex(int row, int col) {
        return (row / 3) * 3 + col / 3;
    }

    /** Renders 81 cell values as 13 lines of a boxed 9 x 9 grid. */
    public static List<String> formatGrid(int[] values) {
        List<String> lines = new ArrayList<>();
        lines.add(BORDER);
        for (int row = 0; row < GRID; row++) {
            if (row > 0 && row % 3 == 0) {
                lines.add(BORDER);
            }
            StringBuilder out = new StringBuilder("| ");
            for (int col = 0; col < GRID; col++) {
                if (col > 0) {
                    out.append(' ');
                    if (col % 3 == 0) {
                        out.append("| ");
                    }
                }
                int value = values[row * GRID + col];
                out.append(value == 0 ? '.' : (char) ('0' + value));
            }
            out.append(" |");
            lines.add(out.toString());
        }
        lines.add(BORDER);
        return lines;
    }

    /** Formats a full 81-digit solution as one compact string. */
    public static String formatSolution(int[] values) {
        StringBuilder out = new StringBuilder(CELL_COUNT);
        for (int value : values) {
            out.append((char) ('0' + value));
        }
        return out.toString();
    }

    // -- board state --------------------------------------------------------

    public int givenCount() {
        int count = 0;
        for (int value : given) {
            if (value != 0) {
                count++;
            }
        }
        return count;
    }

    public int emptyCells() {
        return CELL_COUNT - givenCount();
    }

    public long solves() {
        return solves;
    }

    public long counts() {
        return counts;
    }

    public long nodesVisited() {
        return nodesVisited;
    }

    public long placements() {
        return placements;
    }

    public long backtracks() {
        return backtracks;
    }

    public long constraintChecks() {
        return constraintChecks;
    }

    public long solutionsFound() {
        return solutionsFound;
    }

    public String lastSolution() {
        return lastSolution;
    }

    /** The given digit at (row, col), or 0 when the cell is empty. */
    public int givenValue(int row, int col) {
        return given[row * GRID + col];
    }

    /** A copy of the 81 given digits (0 = empty). */
    public int[] givensCopy() {
        return given.clone();
    }

    // -- board configuration ------------------------------------------------

    private int findConflict(int row, int col, int value, int[] board) {
        int box = boxIndex(row, col);
        for (int index = 0; index < CELL_COUNT; index++) {
            if (board[index] != value) {
                continue;
            }
            int otherRow = index / GRID;
            int otherCol = index % GRID;
            if (otherRow == row || otherCol == col || boxIndex(otherRow, otherCol) == box) {
                return index;
            }
        }
        return -1;
    }

    /** {@code set ROW COL VALUE}: sets a given at (ROW, COL). */
    public void setCell(int row, int col, int value) throws SudokuException {
        int index = row * GRID + col;
        if (given[index] != 0) {
            throw new SudokuException("a given is already set at (" + row + ", " + col + ").");
        }
        int conflict = findConflict(row, col, value, given);
        if (conflict >= 0) {
            throw new SudokuException("given at (" + row + ", " + col
                    + ") conflicts with given at (" + (conflict / GRID) + ", "
                    + (conflict % GRID) + ").");
        }
        given[index] = value;
        lastSolution = null;
    }

    /** {@code unset ROW COL}: removes the given at (ROW, COL). */
    public void unsetCell(int row, int col) throws SudokuException {
        int index = row * GRID + col;
        if (given[index] == 0) {
            throw new SudokuException("no given at (" + row + ", " + col + ").");
        }
        given[index] = 0;
        lastSolution = null;
    }

    /** {@code puzzle STR}: replaces all givens after checking for conflicts. */
    public void loadPuzzle(int[] digits) throws SudokuException {
        for (int index = 0; index < CELL_COUNT; index++) {
            int value = digits[index];
            if (value == 0) {
                continue;
            }
            int row = index / GRID;
            int col = index % GRID;
            int box = boxIndex(row, col);
            for (int earlier = 0; earlier < index; earlier++) {
                if (digits[earlier] != value) {
                    continue;
                }
                int otherRow = earlier / GRID;
                int otherCol = earlier % GRID;
                if (otherRow == row || otherCol == col
                        || boxIndex(otherRow, otherCol) == box) {
                    throw new SudokuException("given at (" + row + ", " + col
                            + ") conflicts with given at (" + otherRow + ", " + otherCol + ").");
                }
            }
        }
        given = digits.clone();
        lastSolution = null;
    }

    /** {@code clear}: drops every given; keeps the cumulative counters. */
    public void clear() {
        given = new int[CELL_COUNT];
        lastSolution = null;
    }

    // -- queries ------------------------------------------------------------

    /**
     * {@code candidates ROW COL}: valid digits for the cell, ascending.
     *
     * <p>A cell holding a given V reports {@code [V]} because the given is the
     * only digit that can stand there. An empty cell reports every digit not
     * yet used in its row, column or box.
     */
    public int[] candidates(int row, int col) {
        int index = row * GRID + col;
        if (given[index] != 0) {
            return new int[] {given[index]};
        }
        boolean[] used = new boolean[10];
        for (int otherCol = 0; otherCol < GRID; otherCol++) {
            used[given[row * GRID + otherCol]] = true;
        }
        for (int otherRow = 0; otherRow < GRID; otherRow++) {
            used[given[otherRow * GRID + col]] = true;
        }
        for (int otherRow = (row / 3) * 3; otherRow < (row / 3) * 3 + 3; otherRow++) {
            for (int otherCol = (col / 3) * 3; otherCol < (col / 3) * 3 + 3; otherCol++) {
                used[given[otherRow * GRID + otherCol]] = true;
            }
        }
        int count = 0;
        for (int digit = 1; digit <= 9; digit++) {
            if (!used[digit]) {
                count++;
            }
        }
        int[] result = new int[count];
        int at = 0;
        for (int digit = 1; digit <= 9; digit++) {
            if (!used[digit]) {
                result[at++] = digit;
            }
        }
        return result;
    }

    /** {@code dump}: read-only view of the givens, empty count and board. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        lines.add("givens: " + givenCount());
        lines.add("empty: " + emptyCells());
        lines.add("board:");
        lines.addAll(formatGrid(given));
        return lines;
    }

    // -- solving ------------------------------------------------------------

    /** {@code solve}: prints the lexicographically first solution, or none. */
    public List<String> solve() {
        SearchResult result = search(1, true, true);
        List<String> lines = new ArrayList<>();
        if (!result.solutions.isEmpty()) {
            lastSolution = formatSolution(result.solutions.get(0));
            lines.addAll(formatGrid(result.solutions.get(0)));
        } else {
            lastSolution = null;
            lines.add("no solution.");
        }
        solves++;
        return lines;
    }

    /** {@code count [LIMIT]}: counts solutions up to LIMIT, capped or exact. */
    public List<String> count(int limit) {
        SearchResult result = search(limit, true, false);
        counts++;
        String suffix = result.capped ? "capped" : "exact";
        return List.of(result.found + " (" + suffix + ")");
    }

    private static final class SearchResult {
        final int found;
        final boolean capped;
        final List<int[]> solutions;

        SearchResult(int found, boolean capped, List<int[]> solutions) {
            this.found = found;
            this.capped = capped;
            this.solutions = solutions;
        }
    }

    /**
     * Walks the search tree with an explicit stack of empty-cell frames.
     *
     * @param limit    caps the number of solutions recorded
     * @param hasLimit whether {@code limit} applies
     * @param collect  whether to copy each solution board
     */
    private SearchResult search(int limit, boolean hasLimit, boolean collect) {
        boolean[][] rowUsed = new boolean[GRID][10];
        boolean[][] colUsed = new boolean[GRID][10];
        boolean[][] boxUsed = new boolean[BOX_COUNT][10];
        int[] cellRow = new int[CELL_COUNT];
        int[] cellCol = new int[CELL_COUNT];
        int[] cellBox = new int[CELL_COUNT];
        int countCells = 0;
        for (int index = 0; index < CELL_COUNT; index++) {
            int value = given[index];
            int row = index / GRID;
            int col = index % GRID;
            int box = boxIndex(row, col);
            if (value != 0) {
                rowUsed[row][value] = true;
                colUsed[col][value] = true;
                boxUsed[box][value] = true;
            } else {
                cellRow[countCells] = row;
                cellCol[countCells] = col;
                cellBox[countCells] = box;
                countCells++;
            }
        }

        List<int[]> solutions = new ArrayList<>();
        int found = 0;
        boolean capped = false;

        if (countCells == 0) {
            found = 1;
            if (collect) {
                solutions.add(given.clone());
            }
            if (hasLimit && found >= limit) {
                capped = true;
            }
        } else {
            int[] nextDigit = new int[countCells];
            int[] placed = new int[countCells];
            Arrays.fill(nextDigit, 1);
            int cell = 0;
            while (cell >= 0) {
                if (nextDigit[cell] > 9) {
                    // This cell is exhausted: step back to the previous cell.
                    nextDigit[cell] = 1;
                    if (cell == 0) {
                        cell = -1;
                    } else {
                        backtracks++;
                        cell--;
                        int row = cellRow[cell];
                        int col = cellCol[cell];
                        int box = cellBox[cell];
                        int digit = placed[cell];
                        rowUsed[row][digit] = false;
                        colUsed[col][digit] = false;
                        boxUsed[box][digit] = false;
                        placed[cell] = 0;
                    }
                    continue;
                }

                int digit = nextDigit[cell];
                nextDigit[cell] = digit + 1;
                int row = cellRow[cell];
                int col = cellCol[cell];
                int box = cellBox[cell];

                nodesVisited++;
                constraintChecks++;
                if (rowUsed[row][digit]) {
                    continue;
                }
                constraintChecks++;
                if (colUsed[col][digit]) {
                    continue;
                }
                constraintChecks++;
                if (boxUsed[box][digit]) {
                    continue;
                }

                placed[cell] = digit;
                rowUsed[row][digit] = true;
                colUsed[col][digit] = true;
                boxUsed[box][digit] = true;
                placements++;

                if (cell == countCells - 1) {
                    found++;
                    if (collect) {
                        int[] board = given.clone();
                        for (int index = 0; index < countCells; index++) {
                            board[cellRow[index] * GRID + cellCol[index]] = placed[index];
                        }
                        solutions.add(board);
                    }
                    if (hasLimit && found >= limit) {
                        capped = true;
                        break;
                    }
                    // Undo the last digit and keep looking in the same cell.
                    rowUsed[row][digit] = false;
                    colUsed[col][digit] = false;
                    boxUsed[box][digit] = false;
                    placed[cell] = 0;
                } else {
                    cell++;
                    nextDigit[cell] = 1;
                }
            }
        }

        solutionsFound += found;
        return new SearchResult(found, capped, solutions);
    }
}
