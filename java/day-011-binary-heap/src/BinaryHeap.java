import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Day 11 — binary heap (priority queue) built from scratch: min-heap and
 * max-heap.
 *
 * <p>The heap is an array-backed complete binary tree: index {@code i} has
 * parent {@code (i - 1) / 2} and children {@code 2 * i + 1} and
 * {@code 2 * i + 2}. No library heap is used; the backing array is a plain
 * {@code Entry[]} and every move is an explicit parent/child comparison and
 * swap.
 *
 * <p>Entries are {@code (key, value, seq)} with a strictly increasing
 * insertion sequence number, so entries never compare equal and the heap has
 * a strict total priority order. In the {@code min} variant an entry precedes
 * another when its key is smaller, or when the keys are equal and its
 * {@code seq} is smaller (earlier insertion first, FIFO). In the {@code max}
 * variant the key comparison is reversed, but the tie-break stays FIFO. Keys
 * are compared by Unicode code point through {@link KeyOrder}.
 *
 * <p>Counter rules (identical to the Python and C versions):
 * <ul>
 *   <li>{@code comparisons} — one per element examined by
 *       {@code contains}/{@code delete} search, and one per priority
 *       comparison between two entries in {@link #precedes}.</li>
 *   <li>{@code swaps} — every exchange of two array slots (sift steps, the
 *       root/last swap of {@code pop}, the hole/last swap of {@code delete}
 *       and the root/last swap of each heapsort step in {@code sort}).</li>
 *   <li>{@code siftUps}/{@code siftDowns} — number of sift routines run; a
 *       sift counts even when it stops immediately. A repair after an
 *       arbitrary delete tries to move up ({@code siftUps++}) and only when
 *       the entry does not precede its parent runs a sift down.</li>
 *   <li>{@code reallocations} — number of times the backing array grew:
 *       capacity starts at 0, the first growth allocates 8 slots and later
 *       growth doubles until the needed size fits.</li>
 * </ul>
 */
public final class BinaryHeap {

    /** Slots allocated by the first growth of an empty heap. */
    public static final int INITIAL_CAPACITY = 8;

    /** One element of the heap: a key, a value and its insertion sequence. */
    public static final class Entry {
        private final String key;
        private final String value;
        private final long seq;

        Entry(String key, String value, long seq) {
            this.key = key;
            this.value = value;
            this.seq = seq;
        }

        public String key() {
            return key;
        }

        public String value() {
            return value;
        }

        public long seq() {
            return seq;
        }

        /** The {@code key=value} text used by pop, peek, sort and dump. */
        public String label() {
            return key + "=" + value;
        }
    }

    private final boolean max;
    private Entry[] entries = new Entry[0];
    private int size;
    private long nextSeq = 1;
    private long comparisons;
    private long swaps;
    private long siftUps;
    private long siftDowns;
    private long reallocations;

    /** Creates a heap for {@code min} or {@code max}. */
    public BinaryHeap(String variant) {
        if ("min".equals(variant)) {
            this.max = false;
        } else if ("max".equals(variant)) {
            this.max = true;
        } else {
            throw new IllegalArgumentException("unknown variant '" + variant + "'");
        }
    }

    public String variant() {
        return max ? "max" : "min";
    }

    public int size() {
        return size;
    }

    public int capacity() {
        return entries.length;
    }

    /** Package-private slot accessor used by the test harness. */
    Entry entryAt(int index) {
        return entries[index];
    }

    public long comparisons() {
        return comparisons;
    }

    public long swaps() {
        return swaps;
    }

    public long siftUps() {
        return siftUps;
    }

    public long siftDowns() {
        return siftDowns;
    }

    public long reallocations() {
        return reallocations;
    }

    private void ensure(int needed) {
        if (needed <= entries.length) {
            return;
        }
        int newCapacity = entries.length == 0 ? INITIAL_CAPACITY : entries.length;
        while (newCapacity < needed) {
            newCapacity *= 2;
        }
        entries = Arrays.copyOf(entries, newCapacity);
        reallocations++;
    }

    private void swapOn(Entry[] arr, int left, int right) {
        Entry temporary = arr[left];
        arr[left] = arr[right];
        arr[right] = temporary;
        swaps++;
    }

    private boolean precedes(Entry a, Entry b) {
        comparisons++;
        int cmp = KeyOrder.compare(a.key, b.key);
        if (cmp != 0) {
            return max ? cmp > 0 : cmp < 0;
        }
        return a.seq < b.seq;
    }

    private void siftUp(int index) {
        siftUps++;
        while (index > 0) {
            int parent = (index - 1) / 2;
            if (!precedes(entries[index], entries[parent])) {
                return;
            }
            swapOn(entries, index, parent);
            index = parent;
        }
    }

    private void siftDownOn(Entry[] arr, int index, int count) {
        siftDowns++;
        while (true) {
            int left = 2 * index + 1;
            if (left >= count) {
                return;
            }
            int right = left + 1;
            int best = left;
            if (right < count && precedes(arr[right], arr[left])) {
                best = right;
            }
            if (precedes(arr[best], arr[index])) {
                swapOn(arr, index, best);
                index = best;
            } else {
                return;
            }
        }
    }

    private void repair(int index) {
        if (index > 0) {
            siftUps++;
            int parent = (index - 1) / 2;
            if (precedes(entries[index], entries[parent])) {
                swapOn(entries, index, parent);
                index = parent;
                while (index > 0) {
                    parent = (index - 1) / 2;
                    if (!precedes(entries[index], entries[parent])) {
                        break;
                    }
                    swapOn(entries, index, parent);
                    index = parent;
                }
                return;
            }
        }
        siftDownOn(entries, index, size);
    }

    /** Inserts a new entry with the next sequence number and sifts it up. */
    public void push(String key, String value) {
        ensure(size + 1);
        entries[size] = new Entry(key, value, nextSeq++);
        size++;
        siftUp(size - 1);
    }

    /** Removes and returns the top entry; throws when the heap is empty. */
    public Entry pop() {
        if (size == 0) {
            throw new HeapException("heap is empty.");
        }
        Entry top = entries[0];
        if (size == 1) {
            entries[0] = null;
            size = 0;
        } else {
            swapOn(entries, 0, size - 1);
            entries[size - 1] = null;
            size--;
            siftDownOn(entries, 0, size);
        }
        return top;
    }

    /** Returns the top entry without removing it. */
    public Entry peek() {
        if (size == 0) {
            throw new HeapException("heap is empty.");
        }
        return entries[0];
    }

    /** Whether any entry has {@code key} (linear scan in array order). */
    public boolean contains(String key) {
        for (int index = 0; index < size; index++) {
            comparisons++;
            if (entries[index].key.equals(key)) {
                return true;
            }
        }
        return false;
    }

    /** Removes the first entry with {@code key} in array order and repairs. */
    public void delete(String key) {
        for (int index = 0; index < size; index++) {
            comparisons++;
            if (entries[index].key.equals(key)) {
                removeAt(index);
                return;
            }
        }
        throw new HeapException("key '" + key + "' not found.");
    }

    private void removeAt(int index) {
        int last = size - 1;
        if (index == last) {
            entries[last] = null;
            size--;
            return;
        }
        swapOn(entries, index, last);
        entries[last] = null;
        size--;
        repair(index);
    }

    /** Removes every entry; capacity and counters are kept. */
    public void clear() {
        Arrays.fill(entries, 0, size, null);
        size = 0;
    }

    /** Replaces the contents with {@code pairs} and runs bottom-up Floyd heapify. */
    public void build(List<Pair> pairs) {
        int count = pairs.size();
        ensure(count);
        Arrays.fill(entries, 0, size, null);
        size = count;
        for (int index = 0; index < count; index++) {
            Pair pair = pairs.get(index);
            entries[index] = new Entry(pair.key(), pair.value(), nextSeq++);
        }
        for (int index = count / 2 - 1; index >= 0; index--) {
            siftDownOn(entries, index, count);
        }
    }

    /** Non-destructive heapsort: {@code key=value} lines in extraction order. */
    public List<String> sortLines() {
        List<String> lines = new ArrayList<>();
        if (size == 0) {
            return lines;
        }
        Entry[] copy = Arrays.copyOf(entries, size);
        for (int end = size - 1; end >= 1; end--) {
            swapOn(copy, 0, end);
            siftDownOn(copy, 0, end);
        }
        for (int index = size - 1; index >= 0; index--) {
            lines.add(copy[index].label());
        }
        return lines;
    }

    /** The current entries as key/value pairs in array order. */
    public List<KeyValue> entries() {
        List<KeyValue> result = new ArrayList<>(size);
        for (int index = 0; index < size; index++) {
            result.add(new KeyValue(entries[index].key, entries[index].value));
        }
        return result;
    }

    /**
     * Pre-order tree lines: {@code <indent><index>: <key>=<value>}, two spaces
     * of indent per depth.
     */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        if (size == 0) {
            return lines;
        }
        int[] stackIndex = new int[size];
        int[] stackDepth = new int[size];
        int top = 0;
        stackIndex[top] = 0;
        stackDepth[top] = 0;
        top++;
        while (top > 0) {
            top--;
            int index = stackIndex[top];
            int depth = stackDepth[top];
            lines.add("  ".repeat(depth) + index + ": " + entries[index].label());
            int right = 2 * index + 2;
            int left = 2 * index + 1;
            if (right < size) {
                stackIndex[top] = right;
                stackDepth[top] = depth + 1;
                top++;
            }
            if (left < size) {
                stackIndex[top] = left;
                stackDepth[top] = depth + 1;
                top++;
            }
        }
        return lines;
    }
}
