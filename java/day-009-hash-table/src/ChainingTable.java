import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;

/**
 * Day 9 — a hash table with separate chaining.
 *
 * <p>An array of buckets, each a singly linked list of nodes. A new node is
 * prepended to the head of its bucket. A lookup walks the chain, so a probe
 * is one node's key compared. Before a new key is inserted, when
 * {@code (size + 1) * 4 > capacity * 3} the capacity doubles; rehashing scans
 * the old buckets in ascending order and each chain from head to tail,
 * prepending each node to its new bucket.
 */
public final class ChainingTable implements HashTable {

    /** Capacity of a new table when {@code --capacity} is not given. */
    public static final int INITIAL_CAPACITY = 8;

    /** Buckets stop doubling at this capacity. */
    public static final int MAX_CAPACITY = 1_048_576;

    /** Message when a new key would need to grow past {@link #MAX_CAPACITY}. */
    public static final String MAX_CAPACITY_MESSAGE =
            "table exceeds the maximum capacity of " + MAX_CAPACITY + ".";

    private static final class Node {
        final String key;
        String value;
        final long hash;
        Node next;

        Node(String key, String value, long hash, Node next) {
            this.key = key;
            this.value = value;
            this.hash = hash;
            this.next = next;
        }
    }

    private Node[] buckets;
    private int capacity;
    private int size;
    private int resizes;
    private int collisions;
    private long probes;
    private int maxChain;

    /** Creates a chaining table with the given initial bucket count. */
    public ChainingTable(int initialCapacity) {
        this.capacity = initialCapacity;
        this.buckets = new Node[initialCapacity];
    }

    @Override
    public String strategyName() {
        return "chaining";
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
        return null;
    }

    @Override
    public Integer maxChain() {
        return maxChain;
    }

    @Override
    public Integer maxProbe() {
        return null;
    }

    @Override
    public int bucketsUsed() {
        int used = 0;
        for (Node node : buckets) {
            if (node != null) {
                used++;
            }
        }
        return used;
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

    private static int chainLength(Node node) {
        int length = 0;
        for (Node current = node; current != null; current = current.next) {
            length++;
        }
        return length;
    }

    private void grow() {
        int newCapacity = capacity * 2;
        Node[] grown = new Node[newCapacity];
        for (int index = 0; index < capacity; index++) {
            Node node = buckets[index];
            while (node != null) {
                Node following = node.next;
                int target = (int) (node.hash & (long) (newCapacity - 1));
                node.next = grown[target];
                grown[target] = node;
                node = following;
            }
        }
        buckets = grown;
        capacity = newCapacity;
        resizes++;
        for (Node node : buckets) {
            int length = chainLength(node);
            if (length > maxChain) {
                maxChain = length;
            }
        }
    }

    @Override
    public boolean put(String key, String value) {
        long hash = Hashing.fnv1a64(key);
        int index = indexFor(hash);
        int examined = 0;
        for (Node node = buckets[index]; node != null; node = node.next) {
            examined++;
            if (node.key.equals(key)) {
                probes += examined;
                node.value = value;
                return true;
            }
        }
        probes += examined;
        if ((size + 1) * 4 > capacity * 3) {
            if (capacity >= MAX_CAPACITY) {
                throw new TableException(MAX_CAPACITY_MESSAGE);
            }
            grow();
            index = indexFor(hash);
        }
        if (buckets[index] != null) {
            collisions++;
        }
        buckets[index] = new Node(key, value, hash, buckets[index]);
        size++;
        int length = chainLength(buckets[index]);
        if (length > maxChain) {
            maxChain = length;
        }
        return false;
    }

    @Override
    public String get(String key) {
        long hash = Hashing.fnv1a64(key);
        int index = indexFor(hash);
        int examined = 0;
        for (Node node = buckets[index]; node != null; node = node.next) {
            examined++;
            if (node.key.equals(key)) {
                probes += examined;
                return node.value;
            }
        }
        probes += examined;
        throw new TableException("key '" + key + "' not found.");
    }

    @Override
    public boolean has(String key) {
        long hash = Hashing.fnv1a64(key);
        int index = indexFor(hash);
        int examined = 0;
        for (Node node = buckets[index]; node != null; node = node.next) {
            examined++;
            if (node.key.equals(key)) {
                probes += examined;
                return true;
            }
        }
        probes += examined;
        return false;
    }

    @Override
    public void delete(String key) {
        long hash = Hashing.fnv1a64(key);
        int index = indexFor(hash);
        int examined = 0;
        Node previous = null;
        for (Node node = buckets[index]; node != null; node = node.next) {
            examined++;
            if (node.key.equals(key)) {
                probes += examined;
                if (previous == null) {
                    buckets[index] = node.next;
                } else {
                    previous.next = node.next;
                }
                node.next = null;
                size--;
                return;
            }
            previous = node;
        }
        probes += examined;
        throw new TableException("key '" + key + "' not found.");
    }

    @Override
    public void clear() {
        buckets = new Node[capacity];
        size = 0;
    }

    @Override
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (int index = 0; index < capacity; index++) {
            Node node = buckets[index];
            if (node == null) {
                continue;
            }
            StringBuilder line = new StringBuilder();
            line.append(index).append(": ");
            boolean first = true;
            while (node != null) {
                if (!first) {
                    line.append(" -> ");
                }
                line.append(node.key).append('=').append(node.value);
                first = false;
                node = node.next;
            }
            lines.add(line.toString());
        }
        return lines;
    }

    @Override
    public List<Entry> entriesSorted() {
        List<Entry> entries = new ArrayList<>(size);
        for (Node node : buckets) {
            while (node != null) {
                entries.add(new Entry(node.key, node.value));
                node = node.next;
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
