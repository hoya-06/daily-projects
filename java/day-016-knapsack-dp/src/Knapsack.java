import java.util.ArrayList;
import java.util.List;

/**
 * Day 16 — 0/1 knapsack solver with a full bottom-up 2-D DP table.
 *
 * <p>The item catalog is a sorted array (an {@code ArrayList}) kept ascending
 * by name in Unicode code-point order, so an item's index is its rank in
 * code-point order. There is no hash map, no library sort and no library
 * solver: {@code add NAME WEIGHT VALUE} inserts at the sorted position
 * ({@code item 'NAME' already exists.} on a duplicate), {@code remove NAME}
 * closes the gap ({@code item 'NAME' does not exist.} when absent).
 *
 * <p>{@link #solve(int)} builds the full 2-D DP table {@code dp[i][c]} for
 * {@code 0 <= i <= n} and {@code 0 <= c <= W} explicitly in memory — bottom-up
 * rows, no recursion, no memoization — where {@code dp[i][c]} is the largest
 * total value achievable with the first {@code i} items (in code-point order)
 * and capacity {@code c}:
 *
 * <pre>
 *   dp[0][c] = 0
 *   dp[i][c] = max(dp[i-1][c], dp[i-1][c - w_i] + v_i)   (c &gt;= w_i)
 *   dp[i][c] = dp[i-1][c]                                 (c &lt;  w_i)
 * </pre>
 *
 * <p>Each {@code dp[i-1][c - w_i] + v_i} is checked 64-bit addition: a sum
 * above {@code 9223372036854775807} stops the run with {@code value overflow
 * on item 'NAME' at capacity C.} The table is capped at 4,000,000 cells; a
 * larger table stops the run with {@code DP table needs R x C = N cells,
 * exceeding the 4000000-cell limit.}
 *
 * <p>Reconstruction backtracks from {@code (n, W)} with the <b>prefer-skip</b>
 * tie-break: when {@code dp[i][c] == dp[i-1][c]} item {@code i} is skipped,
 * so an item is taken only when it strictly raises the optimum over the items
 * before it. Chosen names are printed in code-point order and the used weight
 * is the sum of the chosen weights, as in {@code [a, c] = 15 (weight=7/10)}.
 *
 * <p>{@link #table(int)} runs the same solve (it counts as a solve and
 * updates the last fields) and prints the DP table rows instead of the summary
 * line, limited to 2000 cells: {@code table output is limited to 2000 cells
 * (this table needs N).}
 *
 * <p>Counters are cumulative across {@link #clear()}: {@code solves},
 * {@code dpCells} ({@code (n+1) * (W+1)} per solve, base row included),
 * {@code transitions} ({@code n * (W+1)} per solve) and {@code comparisons}
 * (one take-vs-skip comparison per filled cell where {@code c >= w_i}, i.e.
 * {@code max(0, W - w_i + 1)} per item). A run that fails with a runtime error
 * increments no solver counter.
 */
public final class Knapsack {

    /** Largest weight or value: 2^63 - 1. */
    public static final long MAX_VALUE = 9223372036854775807L;

    /** Largest capacity accepted by solve and table. */
    public static final int MAX_CAPACITY = 1000000;

    /** Largest DP table allocated, in cells: (n+1) * (W+1) must not exceed this. */
    public static final long MAX_CELLS = 4000000L;

    /** Largest DP table printed by table, in cells. */
    public static final long MAX_TABLE_CELLS = 2000L;

    /** One knapsack item: a unique name, a non-negative weight and value. */
    public static final class Item {
        final String name;
        final long weight;
        final long value;

        Item(String name, long weight, long value) {
            this.name = name;
            this.weight = weight;
            this.value = value;
        }

        public String name() {
            return name;
        }

        public long weight() {
            return weight;
        }

        public long value() {
            return value;
        }
    }

    private final List<Item> items = new ArrayList<>();

    // Cumulative counters (kept across clear).
    private long adds;
    private long removes;
    private long solves;
    private long dpCells;
    private long transitions;
    private long comparisons;

    // Results of the most recent completed solve (reset by clear).
    private Long lastCapacity;
    private Long lastValue;
    private Long lastWeight;
    private List<String> lastChosen;

    // -- reporting of names and items ---------------------------------------

    /** Formats item names as {@code [a, b]} (empty list when none). */
    public static String formatNames(List<String> names) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < names.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(names.get(index));
        }
        return out.append(']').toString();
    }

    /** Formats one item as {@code name(w=W, v=V)}. */
    public static String formatItem(Item item) {
        return item.name + "(w=" + item.weight + ", v=" + item.value + ")";
    }

    // -- accessors ----------------------------------------------------------

    public int itemCount() {
        return items.size();
    }

    public List<Item> items() {
        return items;
    }

    public long adds() {
        return adds;
    }

    public long removes() {
        return removes;
    }

    public long solves() {
        return solves;
    }

    public long dpCells() {
        return dpCells;
    }

    public long transitions() {
        return transitions;
    }

    public long comparisons() {
        return comparisons;
    }

    public Long lastCapacity() {
        return lastCapacity;
    }

    public Long lastValue() {
        return lastValue;
    }

    public Long lastWeight() {
        return lastWeight;
    }

    public List<String> lastChosen() {
        return lastChosen;
    }

    // -- item lookup --------------------------------------------------------

    /** Binary search; returns the index of {@code name} or where it belongs. */
    private int lowerBound(String name) {
        int low = 0;
        int high = items.size();
        while (low < high) {
            int middle = (low + high) >>> 1;
            if (KeyOrder.compare(items.get(middle).name, name) < 0) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return low;
    }

    // -- mutation -----------------------------------------------------------

    /** Adds an item at its code-point position; a duplicate name is an error. */
    public void add(String name, long weight, long value) {
        int index = lowerBound(name);
        if (index < items.size() && items.get(index).name.equals(name)) {
            throw new KnapException("item '" + name + "' already exists.");
        }
        items.add(index, new Item(name, weight, value));
        adds++;
    }

    /** Removes an item; a missing name is an error. */
    public void remove(String name) {
        int index = lowerBound(name);
        if (index >= items.size() || !items.get(index).name.equals(name)) {
            throw new KnapException("item '" + name + "' does not exist.");
        }
        items.remove(index);
        removes++;
    }

    /** Drops items and last-solve results; cumulative counters stay. */
    public void clear() {
        items.clear();
        lastCapacity = null;
        lastValue = null;
        lastWeight = null;
        lastChosen = null;
    }

    // -- queries ------------------------------------------------------------

    /** {@code items} command: {@code [a(w=2, v=3), b(w=1, v=5)]}. */
    public String queryItems() {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < items.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(formatItem(items.get(index)));
        }
        return out.append(']').toString();
    }

    /** {@code size} command: number of items. */
    public int querySize() {
        return items.size();
    }

    /** {@code empty} command: whether the catalog has no items. */
    public boolean queryEmpty() {
        return items.isEmpty();
    }

    /** One line per item in code-point order: {@code 1: a (w=2, v=3)}. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (int index = 0; index < items.size(); index++) {
            Item item = items.get(index);
            lines.add((index + 1) + ": " + item.name + " (w=" + item.weight + ", v="
                    + item.value + ")");
        }
        return lines;
    }

    // -- dynamic programming ------------------------------------------------

    private void checkCellCap(long rows, long cols, long cells) {
        if (cells > MAX_CELLS) {
            throw new KnapException("DP table needs " + rows + " x " + cols + " = " + cells
                    + " cells, exceeding the " + MAX_CELLS + "-cell limit.");
        }
    }

    /**
     * Fills and returns the full 2-D DP table (rows 0..n, cols 0..W). Checks
     * the 4,000,000-cell cap before allocating; counters are added only after
     * the build succeeds.
     */
    private long[][] buildTable(int capacity) {
        int count = items.size();
        long rowsLong = (long) count + 1;
        long colsLong = (long) capacity + 1;
        long cells = rowsLong * colsLong;
        checkCellCap(rowsLong, colsLong, cells);

        int rows = (int) rowsLong;
        int cols = (int) colsLong;
        long[][] dp = new long[rows][cols];
        long localComparisons = 0;
        for (int i = 1; i < rows; i++) {
            Item item = items.get(i - 1);
            String name = item.name;
            long weight = item.weight;
            long value = item.value;
            long[] previous = dp[i - 1];
            long[] current = dp[i];
            for (int c = 0; c < cols; c++) {
                long skip = previous[c];
                if (weight <= c) {
                    long base = previous[c - (int) weight];
                    if (base > MAX_VALUE - value) {
                        throw new KnapException("value overflow on item '" + name
                                + "' at capacity " + c + ".");
                    }
                    localComparisons++;
                    long take = base + value;
                    current[c] = take > skip ? take : skip;
                } else {
                    current[c] = skip;
                }
            }
        }

        solves++;
        dpCells += cells;
        transitions += (long) count * (long) cols;
        comparisons += localComparisons;
        return dp;
    }

    /** Result of backtracking: chosen names, used weight and optimal value. */
    private record Reconstruction(List<String> names, int used, long value) {
    }

    private Reconstruction reconstruct(long[][] dp, int capacity) {
        int count = items.size();
        int i = count;
        int remaining = capacity;
        int[] chosen = new int[count];
        int chosenCount = 0;
        while (i > 0) {
            if (dp[i][remaining] == dp[i - 1][remaining]) {
                // Prefer skipping item i when skipping already achieves the optimum.
                i--;
            } else {
                Item item = items.get(i - 1);
                chosen[chosenCount] = i - 1;
                chosenCount++;
                remaining -= (int) item.weight;
                i--;
            }
        }
        List<String> names = new ArrayList<>(chosenCount);
        for (int index = chosenCount - 1; index >= 0; index--) {
            names.add(items.get(chosen[index]).name);
        }
        int used = capacity - remaining;
        long value = dp[count][capacity];
        return new Reconstruction(names, used, value);
    }

    private void recordLast(int capacity, Reconstruction reconstruction) {
        lastCapacity = (long) capacity;
        lastValue = reconstruction.value();
        lastWeight = (long) reconstruction.used();
        lastChosen = reconstruction.names();
    }

    /** Builds the DP table and returns {@code [a, c] = V (weight=U/CAPACITY)}. */
    public String solve(int capacity) {
        long[][] dp = buildTable(capacity);
        Reconstruction reconstruction = reconstruct(dp, capacity);
        recordLast(capacity, reconstruction);
        return formatNames(reconstruction.names()) + " = " + reconstruction.value()
                + " (weight=" + reconstruction.used() + "/" + capacity + ")";
    }

    /**
     * Solves and returns the compact DP table rows. The general 4,000,000-cell
     * cap is checked first (same message as solve), then the 2000-cell limit
     * on printed tables.
     */
    public List<String> table(int capacity) {
        int count = items.size();
        long rowsLong = (long) count + 1;
        long colsLong = (long) capacity + 1;
        long cells = rowsLong * colsLong;
        checkCellCap(rowsLong, colsLong, cells);
        if (cells > MAX_TABLE_CELLS) {
            throw new KnapException("table output is limited to " + MAX_TABLE_CELLS
                    + " cells (this table needs " + cells + ").");
        }
        long[][] dp = buildTable(capacity);
        Reconstruction reconstruction = reconstruct(dp, capacity);
        recordLast(capacity, reconstruction);

        int rows = (int) rowsLong;
        List<String> lines = new ArrayList<>(rows);
        StringBuilder line = new StringBuilder();
        for (int i = 0; i < rows; i++) {
            line.setLength(0);
            if (i == 0) {
                line.append("0: ");
            } else {
                line.append(i).append('(').append(items.get(i - 1).name).append("): ");
            }
            long[] row = dp[i];
            for (int c = 0; c < row.length; c++) {
                if (c > 0) {
                    line.append(' ');
                }
                line.append(row[c]);
            }
            lines.add(line.toString());
        }
        return lines;
    }
}
