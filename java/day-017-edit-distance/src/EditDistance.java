import java.util.ArrayList;
import java.util.List;

/**
 * Day 17 — Levenshtein edit distance with a full bottom-up 2-D DP table.
 *
 * <p>Sequences A (source) and B (target) are arrays of Unicode code points,
 * so a Hangul syllable, an emoji (a surrogate pair in UTF-16) or U+E000 is
 * exactly one element each. For {@code m = len(A)} and {@code n = len(B)} the
 * full table {@code dp[i][j]} for {@code 0 <= i <= m}, {@code 0 <= j <= n} is
 * built bottom-up in one flat {@code long[]} (row-major, {@code i * (n+1) + j}),
 * with no recursion and no memoization:
 *
 * <pre>
 * dp[0][0] = 0
 * dp[i][0] = i * DEL
 * dp[0][j] = j * INS
 * dp[i][j] = min(dp[i-1][j-1] + (0 if A[i-1] == B[j-1] else SUB),
 *                dp[i-1][j]   + DEL,
 *                dp[i][j-1]   + INS)
 * </pre>
 *
 * <p>The table is capped at 4,000,000 cells; costs are at most 1,000,000,000,
 * so every distance fits in a signed 64-bit integer. Reconstruction
 * backtracks from {@code (m, n)} with a deterministic tie-break: diagonal
 * (keep or replace) first, then delete from the source, then insert into the
 * target. The steps come out in forward order.
 */
public final class EditDistance {

    /** Largest insertion, deletion or substitution cost accepted by {@code costs}. */
    public static final long MAX_COST = 1000000000L;

    /** Largest DP table allocated, in cells: (m+1) * (n+1) must not exceed this. */
    public static final long MAX_CELLS = 4000000L;

    /** Largest DP table printed by {@code table}, in cells. */
    public static final long MAX_TABLE_CELLS = 2000L;

    /** The kind of one alignment column. */
    public enum Kind {
        KEEP, REPLACE, DELETE, INSERT
    }

    /** One alignment column; a gap code point is {@code -1}. */
    public static final class Step {
        public final Kind kind;
        public final int source;
        public final int target;

        Step(Kind kind, int source, int target) {
            this.kind = kind;
            this.source = source;
            this.target = target;
        }
    }

    private int[] a = new int[0];
    private int[] b = new int[0];
    private long insCost = 1;
    private long delCost = 1;
    private long subCost = 1;

    private long runs;
    private long dpCells;
    private long comparisons;
    private long matches;
    private long substitutions;
    private long deletions;
    private long insertions;
    private Long lastDistance;

    // -- current sequences and costs ---------------------------------------

    public int lenA() {
        return a.length;
    }

    public int lenB() {
        return b.length;
    }

    public void setA(String text) {
        a = text == null ? new int[0] : text.codePoints().toArray();
    }

    public void setB(String text) {
        b = text == null ? new int[0] : text.codePoints().toArray();
    }

    public void clearA() {
        a = new int[0];
    }

    public void clearB() {
        b = new int[0];
    }

    public void setCosts(long ins, long dele, long sub) {
        insCost = ins;
        delCost = dele;
        subCost = sub;
    }

    public void clear() {
        a = new int[0];
        b = new int[0];
        insCost = 1;
        delCost = 1;
        subCost = 1;
        lastDistance = null;
    }

    // -- queries ------------------------------------------------------------

    public long runs() {
        return runs;
    }

    public long dpCells() {
        return dpCells;
    }

    public long comparisons() {
        return comparisons;
    }

    public long matches() {
        return matches;
    }

    public long substitutions() {
        return substitutions;
    }

    public long deletions() {
        return deletions;
    }

    public long insertions() {
        return insertions;
    }

    public Long lastDistance() {
        return lastDistance;
    }

    /** Appends one code point to {@code out}. */
    static void appendCodePoint(StringBuilder out, int codePoint) {
        out.appendCodePoint(codePoint);
    }

    /** Formats {@code label: t1 t2 ...}; an empty row prints just {@code label:}. */
    static String formatRow(String label, List<String> tokens) {
        if (tokens.isEmpty()) {
            return label + ":";
        }
        return label + ": " + String.join(" ", tokens);
    }

    /** {@code dump}: A, B and the costs in current state, read-only. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        lines.add(rowOf("A", a));
        lines.add(rowOf("B", b));
        lines.add("costs: " + insCost + " " + delCost + " " + subCost);
        return lines;
    }

    private static String rowOf(String label, int[] sequence) {
        if (sequence.length == 0) {
            return label + ":";
        }
        StringBuilder out = new StringBuilder(label).append(": ");
        for (int index = 0; index < sequence.length; index++) {
            if (index > 0) {
                out.append(' ');
            }
            appendCodePoint(out, sequence[index]);
        }
        return out.toString();
    }

    // -- dynamic programming ------------------------------------------------

    static void checkCellCap(long rows, long cols, long cells) {
        if (cells > MAX_CELLS) {
            throw new EditException("DP table needs " + rows + " x " + cols + " = " + cells
                    + " cells, exceeding the " + MAX_CELLS + "-cell limit.");
        }
    }

    private long[] buildTable() {
        int m = a.length;
        int n = b.length;
        long rows = (long) m + 1;
        long colsLong = (long) n + 1;
        long cells = rows * colsLong;
        checkCellCap(rows, colsLong, cells);

        int cols = n + 1;
        long[] dp = new long[(int) cells];
        for (int j = 1; j <= n; j++) {
            dp[j] = j * insCost;
        }
        for (int i = 1; i <= m; i++) {
            int rowStart = i * cols;
            int prevStart = rowStart - cols;
            dp[rowStart] = i * delCost;
            int ai = a[i - 1];
            for (int j = 1; j <= n; j++) {
                long diagonal = dp[prevStart + j - 1] + (ai == b[j - 1] ? 0L : subCost);
                long up = dp[prevStart + j] + delCost;
                long left = dp[rowStart + j - 1] + insCost;
                long best = diagonal <= up ? diagonal : up;
                if (left < best) {
                    best = left;
                }
                dp[rowStart + j] = best;
            }
        }
        return dp;
    }

    private List<Step> backtrack(long[] dp, int m, int n) {
        int cols = n + 1;
        List<Step> reversed = new ArrayList<>();
        int i = m;
        int j = n;
        while (i > 0 || j > 0) {
            if (i > 0 && j > 0) {
                boolean equal = a[i - 1] == b[j - 1];
                long diagonal = dp[(i - 1) * cols + (j - 1)] + (equal ? 0L : subCost);
                if (dp[i * cols + j] == diagonal) {
                    reversed.add(new Step(equal ? Kind.KEEP : Kind.REPLACE, a[i - 1], b[j - 1]));
                    i--;
                    j--;
                    continue;
                }
            }
            if (i > 0 && dp[i * cols + j] == dp[(i - 1) * cols + j] + delCost) {
                reversed.add(new Step(Kind.DELETE, a[i - 1], -1));
                i--;
                continue;
            }
            // i == 0 or the delete candidate is not optimal: j > 0, insert.
            reversed.add(new Step(Kind.INSERT, -1, b[j - 1]));
            j--;
        }
        List<Step> steps = new ArrayList<>(reversed.size());
        for (int index = reversed.size() - 1; index >= 0; index--) {
            steps.add(reversed.get(index));
        }
        return steps;
    }

    private long recordRun(long[] dp, int m, int n, List<Step> steps) {
        long cells = ((long) m + 1) * ((long) n + 1);
        runs++;
        dpCells += cells;
        comparisons += (long) m * n;
        for (Step step : steps) {
            switch (step.kind) {
                case KEEP -> matches++;
                case REPLACE -> substitutions++;
                case DELETE -> deletions++;
                case INSERT -> insertions++;
                default -> throw new IllegalStateException("unknown step kind");
            }
        }
        long distance = dp[m * (n + 1) + n];
        lastDistance = distance;
        return distance;
    }

    private record Run(long[] dp, int m, int n, List<Step> steps, long distance) {
    }

    private Run run() {
        int m = a.length;
        int n = b.length;
        long[] dp = buildTable();
        List<Step> steps = backtrack(dp, m, n);
        long distance = recordRun(dp, m, n, steps);
        return new Run(dp, m, n, steps, distance);
    }

    // -- DP commands --------------------------------------------------------

    /** {@code distance}: builds the table and returns the distance as text. */
    public String distance() {
        return Long.toString(run().distance());
    }

    /** {@code align}: returns the three aligned rows source/symbol/target. */
    public List<String> align() {
        List<Step> steps = run().steps();
        List<String> source = new ArrayList<>(steps.size());
        List<String> symbol = new ArrayList<>(steps.size());
        List<String> target = new ArrayList<>(steps.size());
        for (Step step : steps) {
            source.add(step.source < 0 ? "-" : codePointText(step.source));
            symbol.add(symbolOf(step.kind));
            target.add(step.target < 0 ? "-" : codePointText(step.target));
        }
        List<String> rows = new ArrayList<>();
        rows.add(formatRow("source", source));
        rows.add(formatRow("symbol", symbol));
        rows.add(formatRow("target", target));
        return rows;
    }

    private static String codePointText(int codePoint) {
        StringBuilder out = new StringBuilder();
        out.appendCodePoint(codePoint);
        return out.toString();
    }

    private static String symbolOf(Kind kind) {
        return switch (kind) {
            case KEEP -> "|";
            case REPLACE -> "*";
            case DELETE -> "<";
            case INSERT -> ">";
        };
    }

    /** {@code ops}: one numbered edit-script line per alignment column. */
    public List<String> opsLines() {
        List<Step> steps = run().steps();
        List<String> lines = new ArrayList<>(steps.size());
        int index = 1;
        for (Step step : steps) {
            String line;
            switch (step.kind) {
                case KEEP -> line = index + ": keep " + codePointText(step.source);
                case REPLACE -> line = index + ": replace " + codePointText(step.source) + "->"
                        + codePointText(step.target);
                case DELETE -> line = index + ": delete " + codePointText(step.source);
                case INSERT -> line = index + ": insert " + codePointText(step.target);
                default -> throw new IllegalStateException("unknown step kind");
            }
            lines.add(line);
            index++;
        }
        return lines;
    }

    /** {@code table}: solves and returns the compact DP table rows. */
    public List<String> table() {
        int m = a.length;
        int n = b.length;
        long rows = (long) m + 1;
        long colsLong = (long) n + 1;
        long cells = rows * colsLong;
        checkCellCap(rows, colsLong, cells);
        if (cells > MAX_TABLE_CELLS) {
            throw new EditException("table output is limited to " + MAX_TABLE_CELLS
                    + " cells (this table needs " + cells + ").");
        }
        Run solved = run();
        long[] dp = solved.dp();
        int cols = n + 1;
        List<String> lines = new ArrayList<>();
        for (int i = 0; i <= m; i++) {
            StringBuilder row = new StringBuilder();
            if (i == 0) {
                row.append("0: ");
            } else {
                row.append(i).append('(');
                appendCodePoint(row, a[i - 1]);
                row.append("): ");
            }
            for (int j = 0; j <= n; j++) {
                if (j > 0) {
                    row.append(' ');
                }
                row.append(dp[i * cols + j]);
            }
            lines.add(row.toString());
        }
        return lines;
    }
}
