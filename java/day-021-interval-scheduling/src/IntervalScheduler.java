import java.util.ArrayList;
import java.util.List;

/**
 * Day 021 — greedy interval scheduling, weighted interval scheduling and
 * interval merging.
 *
 * <p>Intervals are half-open {@code [start, end)} with non-negative int64
 * endpoints {@code 0 <= start < end <= 9223372036854775807}, a unique name
 * and a non-negative int64 weight (default 1). Touching intervals such as
 * {@code [1, 3)} and {@code [3, 5)} do not overlap and are compatible.
 *
 * <p>The catalog is a list kept ascending by name in Unicode code-point
 * order ({@link KeyOrder}), searched by binary search. No library sort is
 * used anywhere: every ordering comes from a <b>hand-written stable
 * bottom-up iterative merge sort</b> that counts one key comparison per
 * element comparison while both runs being merged hold an element.
 *
 * <p>Sort keys (total orders because names are unique):
 * <ul>
 *   <li>finish key {@code (end, start, name)} — for {@code schedule} and
 *       {@code weighted};</li>
 *   <li>start key {@code (start, end, name)} — for {@code merge}.</li>
 * </ul>
 *
 * <p>{@code schedule} is greedy earliest-finish activity selection.
 * {@code weighted} is bottom-up DP with binary-searched predecessors and a
 * prefer-skip backtrack (take interval i only when it strictly improves on
 * skipping). {@code merge} merges overlapping and touching intervals in
 * start-key order.
 */
public final class IntervalScheduler {

    /** Largest endpoint or weight: 2^63 - 1. */
    public static final long MAX_VALUE = 9223372036854775807L;

    /** Weight of an interval added without one. */
    public static final long DEFAULT_WEIGHT = 1L;

    /** One named half-open interval {@code [start, end)} with a weight. */
    public static final class Interval {
        public final String name;
        public final long start;
        public final long end;
        public final long weight;

        public Interval(String name, long start, long end, long weight) {
            this.name = name;
            this.start = start;
            this.end = end;
            this.weight = weight;
        }
    }

    /** Key comparison function: -1, 0 or 1. */
    @FunctionalInterface
    public interface KeyCompare {
        int compare(Interval left, Interval right);
    }

    /** Finish key order: {@code (end, start, name)} ascending. */
    public static int compareFinish(Interval a, Interval b) {
        if (a.end != b.end) {
            return a.end < b.end ? -1 : 1;
        }
        if (a.start != b.start) {
            return a.start < b.start ? -1 : 1;
        }
        return KeyOrder.compare(a.name, b.name);
    }

    /** Start key order: {@code (start, end, name)} ascending. */
    public static int compareStart(Interval a, Interval b) {
        if (a.start != b.start) {
            return a.start < b.start ? -1 : 1;
        }
        if (a.end != b.end) {
            return a.end < b.end ? -1 : 1;
        }
        return KeyOrder.compare(a.name, b.name);
    }

    /** The sorted copy and the number of key comparisons the sort made. */
    public record SortResult(Interval[] items, long comparisons) {
    }

    /**
     * Stable bottom-up iterative merge sort (no library sort).
     *
     * <p>Pass widths 1, 2, 4, ... while {@code width < n}; each pass merges
     * runs {@code [left, mid)} and {@code [mid, right)}. The left run wins on
     * equal keys (stability). One comparison is counted per element
     * comparison while both runs hold an element.
     */
    public static SortResult mergeSort(Interval[] input, KeyCompare compare) {
        int count = input.length;
        Interval[] source = new Interval[count];
        Interval[] target = new Interval[count];
        System.arraycopy(input, 0, source, 0, count);
        long comparisons = 0;
        for (int width = 1; width < count; width *= 2) {
            int left = 0;
            while (left < count) {
                int mid = Math.min(left + width, count);
                int right = Math.min(left + 2 * width, count);
                int i = left;
                int j = mid;
                int k = left;
                while (i < mid && j < right) {
                    comparisons++;
                    if (compare.compare(source[j], source[i]) < 0) {
                        target[k] = source[j];
                        j++;
                    } else {
                        target[k] = source[i];
                        i++;
                    }
                    k++;
                }
                while (i < mid) {
                    target[k] = source[i];
                    i++;
                    k++;
                }
                while (j < right) {
                    target[k] = source[j];
                    j++;
                    k++;
                }
                left += 2 * width;
            }
            Interval[] swap = source;
            source = target;
            target = swap;
            if (width > count / 2) {
                break; // next doubling would pass count; avoids int overflow
            }
        }
        return new SortResult(source, comparisons);
    }

    // -- state -------------------------------------------------------------

    private final List<Interval> intervals = new ArrayList<>();

    private long adds;
    private long removes;
    private long sorts;
    private long comparisons;
    private long schedules;
    private long weighteds;
    private long merges;

    private Long lastScheduleCount;
    private Long lastWeightedValue;

    // -- accessors ---------------------------------------------------------

    public int intervalCount() {
        return intervals.size();
    }

    public List<Interval> intervals() {
        return intervals;
    }

    public long adds() {
        return adds;
    }

    public long removes() {
        return removes;
    }

    public long sorts() {
        return sorts;
    }

    public long comparisons() {
        return comparisons;
    }

    public long schedules() {
        return schedules;
    }

    public long weighteds() {
        return weighteds;
    }

    public long merges() {
        return merges;
    }

    public Long lastScheduleCount() {
        return lastScheduleCount;
    }

    public Long lastWeightedValue() {
        return lastWeightedValue;
    }

    // -- catalog -----------------------------------------------------------

    /** Returns the index of {@code name}, or {@code -(insertion point) - 1}. */
    private int search(String name) {
        int low = 0;
        int high = intervals.size();
        while (low < high) {
            int middle = (low + high) >>> 1;
            if (KeyOrder.compare(intervals.get(middle).name, name) < 0) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        if (low < intervals.size() && KeyOrder.compare(intervals.get(low).name, name) == 0) {
            return low;
        }
        return -(low + 1);
    }

    private void resetLast() {
        lastScheduleCount = null;
        lastWeightedValue = null;
    }

    public void add(String name, long start, long end, long weight) throws SchedulerException {
        int found = search(name);
        if (found >= 0) {
            throw new SchedulerException("interval '" + name + "' already exists.");
        }
        intervals.add(-(found + 1), new Interval(name, start, end, weight));
        adds++;
        resetLast();
    }

    public void remove(String name) throws SchedulerException {
        int found = search(name);
        if (found < 0) {
            throw new SchedulerException("interval '" + name + "' does not exist.");
        }
        intervals.remove(found);
        removes++;
        resetLast();
    }

    public void clear() {
        intervals.clear();
        resetLast();
    }

    /** One line per interval in name code-point order. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (Interval item : intervals) {
            lines.add(item.name + ": [" + item.start + ", " + item.end + ") w=" + item.weight);
        }
        return lines;
    }

    private Interval[] snapshot() {
        Interval[] copy = new Interval[intervals.size()];
        for (int index = 0; index < copy.length; index++) {
            copy[index] = intervals.get(index);
        }
        return copy;
    }

    // -- greedy activity selection ------------------------------------------

    /** Greedy earliest-finish activity selection; returns the summary line. */
    public String schedule() {
        SortResult sorted = mergeSort(snapshot(), IntervalScheduler::compareFinish);
        Interval[] ordered = sorted.items();
        List<String> chosen = new ArrayList<>();
        boolean haveLast = false;
        long lastEnd = 0;
        for (Interval item : ordered) {
            if (!haveLast || item.start >= lastEnd) {
                chosen.add(item.name);
                lastEnd = item.end;
                haveLast = true;
            }
        }
        sorts++;
        comparisons += sorted.comparisons();
        schedules++;
        lastScheduleCount = (long) chosen.size();
        return "[" + String.join(", ", chosen) + "] (count=" + chosen.size() + ")";
    }

    // -- weighted interval scheduling ---------------------------------------

    /** Bottom-up DP + binary search with prefer-skip backtrack. */
    public String weighted() throws SchedulerException {
        SortResult sorted = mergeSort(snapshot(), IntervalScheduler::compareFinish);
        Interval[] ordered = sorted.items();
        int count = ordered.length;

        int[] predecessors = new int[count];
        for (int i = 0; i < count; i++) {
            long target = ordered[i].start;
            int low = 0;
            int high = i - 1;
            int best = -1;
            while (low <= high) {
                int middle = (low + high) >>> 1;
                if (ordered[middle].end <= target) {
                    best = middle;
                    low = middle + 1;
                } else {
                    high = middle - 1;
                }
            }
            predecessors[i] = best;
        }

        long[] dp = new long[count + 1];
        for (int i = 1; i <= count; i++) {
            Interval item = ordered[i - 1];
            long base = dp[predecessors[i - 1] + 1];
            if (base > MAX_VALUE - item.weight) {
                throw new SchedulerException("weight overflow on interval '" + item.name + "'.");
            }
            long take = base + item.weight;
            long skip = dp[i - 1];
            dp[i] = take > skip ? take : skip;
        }

        List<Integer> chosen = new ArrayList<>();
        int position = count;
        while (position > 0) {
            Interval item = ordered[position - 1];
            long base = dp[predecessors[position - 1] + 1];
            long take = base + item.weight;
            if (take > dp[position - 1]) {
                chosen.add(position - 1);
                position = predecessors[position - 1] + 1;
            } else {
                position--;
            }
        }
        List<String> names = new ArrayList<>();
        for (int index = chosen.size() - 1; index >= 0; index--) {
            names.add(ordered[chosen.get(index)].name);
        }
        long total = dp[count];

        sorts++;
        comparisons += sorted.comparisons();
        weighteds++;
        lastWeightedValue = total;
        return "[" + String.join(", ", names) + "] = " + total + " (count=" + names.size() + ")";
    }

    // -- interval merging ---------------------------------------------------

    /** Merges overlapping and touching intervals; one line per merged range. */
    public List<String> merge() {
        SortResult sorted = mergeSort(snapshot(), IntervalScheduler::compareStart);
        Interval[] ordered = sorted.items();
        List<String> lines = new ArrayList<>();
        if (ordered.length > 0) {
            long currentStart = ordered[0].start;
            long currentEnd = ordered[0].end;
            for (int index = 1; index < ordered.length; index++) {
                Interval item = ordered[index];
                if (item.start <= currentEnd) {
                    if (item.end > currentEnd) {
                        currentEnd = item.end;
                    }
                } else {
                    lines.add("[" + currentStart + ", " + currentEnd + ")");
                    currentStart = item.start;
                    currentEnd = item.end;
                }
            }
            lines.add("[" + currentStart + ", " + currentEnd + ")");
        }
        sorts++;
        comparisons += sorted.comparisons();
        merges++;
        return lines;
    }
}
