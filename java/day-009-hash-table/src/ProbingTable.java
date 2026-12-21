import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;

/**
 * Day 9 — a hash table with open addressing, linear probing and tombstones.
 *
 * <p>An array of slots, each EMPTY, OCCUPIED or TOMBSTONE. Deleting an entry
 * writes a tombstone rather than emptying the slot, so lookups keep walking
 * past it; the first EMPTY slot ends an unsuccessful search and an insertion
 * reuses the first tombstone on its probe path. Before a new key is inserted,
 * when {@code (used + 1) * 4 > capacity * 3} — {@code used} counts occupied
 * slots and tombstones — the capacity doubles and the occupied entries are
 * rehashed by linear probing in ascending old slot order, dropping the
 * tombstones. Counting tombstones keeps at least a quarter of the slots
 * EMPTY, so every lookup terminates.
 */
public final class ProbingTable implements HashTable {

    /** Capacity of a new table when {@code --capacity} is not given. */
    public static final int INITIAL_CAPACITY = 8;

    /** Buckets stop doubling at this capacity. */
    public static final int MAX_CAPACITY = 1_048_576;

    /** Message when a new key would need to grow past {@link #MAX_CAPACITY}. */
    public static final String MAX_CAPACITY_MESSAGE =
            "table exceeds the maximum capacity of " + MAX_CAPACITY + ".";

    private static final byte EMPTY = 0;
    private static final byte OCCUPIED = 1;
    private static final byte TOMBSTONE = 2;

    private record Search(boolean found, int index, int probes) {
    }

    private String[] keys;
    private String[] values;
    private long[] hashes;
    private byte[] states;
    private int capacity;
    private int size;
    private int used;
    private int tombstones;
    private int resizes;
    private int collisions;
    private long probes;
    private int maxProbe;

    /** Creates a probing table with the given initial slot count. */
    public ProbingTable(int initialCapacity) {
        this.capacity = initialCapacity;
        this.states = new byte[initialCapacity];
        this.keys = new String[initialCapacity];
        this.values = new String[initialCapacity];
        this.hashes = new long[initialCapacity];
    }

    @Override
    public String strategyName() {
        return "probing";
    }

    @Override
    public int capacity() {
        return capacity;
    }

    @Override
    public int size() {
        return size;
    }

    @Override
    public Integer tombstones() {
        return tombstones;
    }

    @Override
    public Integer maxChain() {
        return null;
    }

    @Override
    public Integer maxProbe() {
        return maxProbe;
    }

    @Override
    public int bucketsUsed() {
        return size;
    }

    @Override
    public int resizes() {
        return resizes;
    }

    @Override
    public int collisions() {
        return collisions;
    }

    @Override
    public long probes() {
        return probes;
    }

    private int indexFor(long hash) {
        return (int) (hash & (long) (capacity - 1));
    }

    /**
     * Probes for {@code key}. When not found, {@code index} is the slot to
     * insert into: the first tombstone on the probe path, or the empty slot
     * where probing stopped.
     */
    private Search search(String key, long hash) {
        int mask = capacity - 1;
        int index = (int) (hash & (long) mask);
        int count = 0;
        int firstTombstone = -1;
        for (int step = 0; step < capacity; step++) {
            count++;
            byte state = states[index];
            if (state == EMPTY) {
                int target = firstTombstone >= 0 ? firstTombstone : index;
                return new Search(false, target, count);
            }
            if (state == TOMBSTONE) {
                if (firstTombstone < 0) {
                    firstTombstone = index;
                }
            } else if (keys[index].equals(key)) {
                return new Search(true, index, count);
            }
            index = (index + 1) & mask;
        }
        // Unreachable while the load invariant keeps EMPTY slots present.
        return new Search(false, firstTombstone >= 0 ? firstTombstone : -1, count);
    }

    private void recordProbes(int count) {
        probes += count;
        if (count > maxProbe) {
            maxProbe = count;
        }
    }

    private void grow() {
        int newCapacity = capacity * 2;
        byte[] newStates = new byte[newCapacity];
        String[] newKeys = new String[newCapacity];
        String[] newValues = new String[newCapacity];
        long[] newHashes = new long[newCapacity];
        int mask = newCapacity - 1;
        for (int index = 0; index < capacity; index++) {
            if (states[index] != OCCUPIED) {
                continue;
            }
            long hash = hashes[index];
            int target = (int) (hash & (long) mask);
            while (newStates[target] == OCCUPIED) {
                target = (target + 1) & mask;
            }
            newStates[target] = OCCUPIED;
            newKeys[target] = keys[index];
            newValues[target] = values[index];
            newHashes[target] = hash;
        }
        capacity = newCapacity;
        states = newStates;
        keys = newKeys;
        values = newValues;
        hashes = newHashes;
        used = size;
        tombstones = 0;
        resizes++;
    }

    @Override
    public boolean put(String key, String value) {
        long hash = Hashing.fnv1a64(key);
        Search result = search(key, hash);
        recordProbes(result.probes());
        if (result.found()) {
            values[result.index()] = value;
            return true;
        }
        if ((used + 1) * 4 > capacity * 3) {
            if (capacity >= MAX_CAPACITY) {
                throw new TableException(MAX_CAPACITY_MESSAGE);
            }
            grow();
            result = search(key, hash);
            recordProbes(result.probes());
        }
        int home = indexFor(hash);
        if (states[home] == OCCUPIED) {
            collisions++;
        }
        int index = result.index();
        if (states[index] == TOMBSTONE) {
            tombstones--;
        } else {
            used++;
        }
        states[index] = OCCUPIED;
        keys[index] = key;
        values[index] = value;
        hashes[index] = hash;
        size++;
        return false;
    }

    @Override
    public String get(String key) {
        long hash = Hashing.fnv1a64(key);
        Search result = search(key, hash);
        recordProbes(result.probes());
        if (!result.found()) {
            throw new TableException("key '" + key + "' not found.");
        }
        return values[result.index()];
    }

    @Override
    public boolean has(String key) {
        long hash = Hashing.fnv1a64(key);
        Search result = search(key, hash);
        recordProbes(result.probes());
        return result.found();
    }

    @Override
    public void delete(String key) {
        long hash = Hashing.fnv1a64(key);
        Search result = search(key, hash);
        recordProbes(result.probes());
        if (!result.found()) {
            throw new TableException("key '" + key + "' not found.");
        }
        int index = result.index();
        states[index] = TOMBSTONE;
        keys[index] = null;
        values[index] = null;
        hashes[index] = 0;
        tombstones++;
        size--;
    }

    @Override
    public void clear() {
        states = new byte[capacity];
        keys = new String[capacity];
        values = new String[capacity];
        hashes = new long[capacity];
        size = 0;
        used = 0;
        tombstones = 0;
    }

    @Override
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (int index = 0; index < capacity; index++) {
            if (states[index] == OCCUPIED) {
                lines.add(index + ": " + keys[index] + "=" + values[index]);
            } else if (states[index] == TOMBSTONE) {
                lines.add(index + ": <tombstone>");
            }
        }
        return lines;
    }

    @Override
    public List<Entry> entriesSorted() {
        List<Entry> entries = new ArrayList<>(size);
        for (int index = 0; index < capacity; index++) {
            if (states[index] == OCCUPIED) {
                entries.add(new Entry(keys[index], values[index]));
            }
        }
        entries.sort(Comparator.comparing(Entry::key, Hashing::compareCodePoints));
        return entries;
    }

    @Override
    public int loadThousandths() {
        return (int) (((long) size * 1000 + capacity / 2) / capacity);
    }
}
