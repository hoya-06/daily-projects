import java.util.ArrayList;
import java.util.List;

/**
 * Day 19 — the N-Queens solver: board state, iterative backtracking, counters.
 *
 * <p>The search is a hand-written iterative backtracking walk over an explicit
 * stack (one slot per row), so no recursion depth is ever used:
 *
 * <ul>
 *   <li>the board is {@code N x N} with {@code 1 <= N <= 16} (default 8), rows
 *       and columns indexed {@code 0..N-1};</li>
 *   <li>a row either holds a <em>fixed</em> queen ({@code place ROW COL}) or is
 *       free; fixed queens never share a row, column or diagonal;</li>
 *   <li>constraints are three plain boolean arrays — {@code colUsed[col]},
 *       {@code diagSum[row + col]} and {@code diagDiff[row - col + N - 1]} —
 *       checked in that order, stopping at the first conflict;</li>
 *   <li>for each row {@code 0..N-1} the search tries candidate columns in
 *       strictly ascending order: {@code 0..N-1} for a free row, and the single
 *       fixed column for a row that holds a fixed queen. Because the walk is
 *       depth-first in that order, the first solution found is the
 *       lexicographically smallest column vector {@code [c0, c1, ..., cN-1]}.</li>
 * </ul>
 *
 * <p>Deterministic counters (identical in Python, Java and C):
 *
 * <ul>
 *   <li>{@code nodesVisited} — one per candidate placement examined, whether
 *       rejected or accepted;</li>
 *   <li>{@code placements} — one per candidate that passed all three checks and
 *       was placed;</li>
 *   <li>{@code backtracks} — one per time a row ran out of candidates and the
 *       search stepped back to the previous row (the root row is not counted,
 *       and the undo right after recording a solution is not a step back);</li>
 *   <li>{@code constraintChecks} — one per boolean-array lookup: the column
 *       check is always counted, the diagonal-sum check only when the column
 *       was free, and the diagonal-difference check only when both earlier
 *       checks passed;</li>
 *   <li>{@code solutionsFound} — one per complete solution reached.</li>
 * </ul>
 */
public final class NQueens {

    /** Board size used before the first {@code size} command and after {@code clear}. */
    public static final int DEFAULT_SIZE = 8;

    /** Largest board size accepted by {@code size}. */
    public static final int MAX_SIZE = 16;

    /** {@code count} is refused above this size (the exhaustive search is too slow). */
    public static final int COUNT_LIMIT = 13;

    /** Number of solutions {@code list} prints when no LIMIT is given. */
    public static final int DEFAULT_LIST_LIMIT = 10;

    /** Largest LIMIT accepted by {@code list}. */
    public static final int MAX_LIST_LIMIT = 1000;

    private int size = DEFAULT_SIZE;
    private int[] fixed = new int[DEFAULT_SIZE];

    // Cumulative counters (kept across size / place / remove / clear).
    private long solves;
    private long counts;
    private long lists;
    private long nodesVisited;
    private long placements;
    private long backtracks;
    private long constraintChecks;
    private long solutionsFound;

    /** Last solution printed by {@code solve}, or null. */
    private int[] lastSolution;

    /** A fresh solver on the default 8 x 8 board with no fixed queens. */
    public NQueens() {
        java.util.Arrays.fill(fixed, -1);
    }

    // -- board configuration ------------------------------------------------

    public int size() {
        return size;
    }

    public long solves() {
        return solves;
    }

    public long counts() {
        return counts;
    }

    public long lists() {
        return lists;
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

    /** Last solution printed by {@code solve}, or null. The array is a copy's source. */
    public int[] lastSolution() {
        return lastSolution == null ? null : lastSolution.clone();
    }

    /** Number of currently fixed queens. */
    public int fixedCount() {
        int count = 0;
        for (int column : fixed) {
            if (column >= 0) {
                count++;
            }
        }
        return count;
    }

    /** {@code size N}: resets the board, drops fixed queens and last result. */
    public void setSize(int newSize) {
        size = newSize;
        fixed = new int[newSize];
        java.util.Arrays.fill(fixed, -1);
        lastSolution = null;
    }

    /** {@code place ROW COL}: fixes a queen at (ROW, COL). */
    public void place(int row, int column) throws NQueensException {
        int n = size;
        if (row >= n || column >= n) {
            throw new NQueensException("position (" + row + ", " + column
                    + ") is outside the " + n + " x " + n + " board.");
        }
        if (fixed[row] == column) {
            throw new NQueensException("a queen is already fixed at (" + row + ", "
                    + column + ").");
        }
        for (int otherRow = 0; otherRow < n; otherRow++) {
            int otherColumn = fixed[otherRow];
            if (otherColumn < 0) {
                continue;
            }
            if (otherRow == row || otherColumn == column
                    || otherRow - otherColumn == row - column
                    || otherRow + otherColumn == row + column) {
                throw new NQueensException("queen at (" + row + ", " + column
                        + ") conflicts with fixed queen at (" + otherRow + ", "
                        + otherColumn + ").");
            }
        }
        fixed[row] = column;
        lastSolution = null;
    }

    /** {@code remove ROW COL}: removes the fixed queen at (ROW, COL). */
    public void remove(int row, int column) throws NQueensException {
        int n = size;
        if (row >= n || column >= n) {
            throw new NQueensException("position (" + row + ", " + column
                    + ") is outside the " + n + " x " + n + " board.");
        }
        if (fixed[row] != column) {
            throw new NQueensException("no fixed queen at (" + row + ", " + column + ").");
        }
        fixed[row] = -1;
        lastSolution = null;
    }

    /** {@code clear}: back to the default board; keeps the counters. */
    public void clear() {
        size = DEFAULT_SIZE;
        fixed = new int[DEFAULT_SIZE];
        java.util.Arrays.fill(fixed, -1);
        lastSolution = null;
    }

    // -- queries ------------------------------------------------------------

    /** {@code dump}: read-only view of the size, fixed queens and board. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        lines.add("size: " + size);
        StringBuilder fixedText = new StringBuilder("fixed: [");
        boolean first = true;
        for (int row = 0; row < size; row++) {
            if (fixed[row] >= 0) {
                if (!first) {
                    fixedText.append(", ");
                }
                fixedText.append('(').append(row).append(", ").append(fixed[row]).append(')');
                first = false;
            }
        }
        fixedText.append(']');
        lines.add(fixedText.toString());
        lines.add("board:");
        for (int row = 0; row < size; row++) {
            StringBuilder cells = new StringBuilder();
            for (int column = 0; column < size; column++) {
                if (column > 0) {
                    cells.append(' ');
                }
                cells.append(fixed[row] == column ? 'Q' : '.');
            }
            lines.add(cells.toString());
        }
        return lines;
    }

    /** Formats a column vector as {@code [c0, c1, ..., cN-1]}. */
    public static String formatSolution(int[] solution) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < solution.length; index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(solution[index]);
        }
        return out.append(']').toString();
    }

    /** Renders a solution board as {@code N} lines of {@code Q} and {@code .} cells. */
    public static List<String> formatBoard(int[] solution) {
        List<String> lines = new ArrayList<>();
        int n = solution.length;
        for (int row = 0; row < n; row++) {
            StringBuilder cells = new StringBuilder();
            for (int column = 0; column < n; column++) {
                if (column > 0) {
                    cells.append(' ');
                }
                cells.append(solution[row] == column ? 'Q' : '.');
            }
            lines.add(cells.toString());
        }
        return lines;
    }

    // -- solving ------------------------------------------------------------

    /** {@code solve}: prints the lexicographically first solution, or none. */
    public List<String> solve() {
        List<int[]> solutions = new ArrayList<>();
        search(1, true, true, solutions);
        List<String> lines = new ArrayList<>();
        if (!solutions.isEmpty()) {
            lastSolution = solutions.get(0);
            lines.add(formatSolution(lastSolution));
            lines.addAll(formatBoard(lastSolution));
        } else {
            lastSolution = null;
            lines.add("no solution.");
        }
        solves++;
        return lines;
    }

    /** {@code count}: counts every valid solution respecting fixed queens. */
    public List<String> count() throws NQueensException {
        if (size > COUNT_LIMIT) {
            throw new NQueensException("board size " + size
                    + " exceeds the count limit of " + COUNT_LIMIT + ".");
        }
        int found = search(0, false, false, new ArrayList<>());
        counts++;
        return List.of(Integer.toString(found));
    }

    /** {@code list [LIMIT]}: lists up to LIMIT solutions lexicographically. */
    public List<String> listSolutions(int limit) {
        List<int[]> solutions = new ArrayList<>();
        search(limit, true, true, solutions);
        lists++;
        List<String> lines = new ArrayList<>();
        for (int[] solution : solutions) {
            lines.add(formatSolution(solution));
        }
        return lines;
    }

    // -- the iterative backtracking search ----------------------------------

    /**
     * Walks the search tree with an explicit stack of row frames.
     *
     * @param limit    caps the number of solutions recorded when {@code hasLimit}
     * @param hasLimit whether {@code limit} applies (false = explore everything)
     * @param collect  whether to copy each solution into {@code solutions}
     * @param solutions receives the recorded solutions in discovery order
     * @return the number of solutions found in this run
     */
    private int search(int limit, boolean hasLimit, boolean collect, List<int[]> solutions) {
        int n = size;
        boolean[] colUsed = new boolean[n];
        boolean[] diagSum = new boolean[2 * n - 1];
        boolean[] diagDiff = new boolean[2 * n - 1];
        int[] placed = new int[n];
        int[] nextCandidate = new int[n];
        java.util.Arrays.fill(placed, -1);

        int found = 0;
        int row = 0;

        while (row >= 0) {
            int candidateCount = fixed[row] >= 0 ? 1 : n;
            if (nextCandidate[row] >= candidateCount) {
                // This row is exhausted: step back to the previous row.
                nextCandidate[row] = 0;
                if (row == 0) {
                    row = -1;
                } else {
                    backtracks++;
                    row--;
                    int column = placed[row];
                    colUsed[column] = false;
                    diagSum[row + column] = false;
                    diagDiff[row - column + n - 1] = false;
                    placed[row] = -1;
                }
                continue;
            }

            int candidate = nextCandidate[row];
            nextCandidate[row] = candidate + 1;
            int column = fixed[row] >= 0 ? fixed[row] : candidate;

            nodesVisited++;
            constraintChecks++;
            if (colUsed[column]) {
                continue;
            }
            constraintChecks++;
            if (diagSum[row + column]) {
                continue;
            }
            constraintChecks++;
            if (diagDiff[row - column + n - 1]) {
                continue;
            }

            placed[row] = column;
            colUsed[column] = true;
            diagSum[row + column] = true;
            diagDiff[row - column + n - 1] = true;
            placements++;

            if (row == n - 1) {
                found++;
                if (collect) {
                    solutions.add(placed.clone());
                }
                if (hasLimit && found >= limit) {
                    break;
                }
                // Undo the last queen and keep looking in the same row.
                colUsed[column] = false;
                diagSum[row + column] = false;
                diagDiff[row - column + n - 1] = false;
                placed[row] = -1;
            } else {
                row++;
                nextCandidate[row] = 0;
            }
        }

        solutionsFound += found;
        return found;
    }
}
