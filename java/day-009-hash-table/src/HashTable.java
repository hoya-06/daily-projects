import java.util.List;

/**
 * Day 9 — the interface both hash table strategies implement.
 *
 * <p>{@link ChainingTable} resolves collisions with separate chaining (an
 * array of buckets, each a singly linked list); {@link ProbingTable} uses
 * open addressing with linear probing and tombstones. The engine only talks
 * to this interface, so both strategies are held to the same observable
 * behaviour by construction.
 */
public interface HashTable {

    /** One stored key and value. */
    record Entry(String key, String value) {
    }

    /** The name shown in reports: {@code chaining} or {@code probing}. */
    String strategyName();

    /** Current number of buckets/slots. */
    int capacity();

    /** Number of entries currently stored. */
    int size();

    /** Probing only: current tombstones, or {@code null} for chaining. */
    Integer tombstones();

    /** Chaining only: longest bucket chain ever reached, or {@code null} for probing. */
    Integer maxChain();

    /** Probing only: largest probe count of any single search, or {@code null} for chaining. */
    Integer maxProbe();

    /** Buckets holding at least one entry (chaining) or occupied slots (probing). */
    int bucketsUsed();

    /** Number of growth rehashes. */
    int resizes();

    /** Number of new-key puts whose home bucket/slot was occupied. */
    int collisions();

    /** Total nodes/slots examined by put, get, has and delete. */
    long probes();

    /** Inserts or updates {@code key}; returns {@code true} when it overwrote. */
    boolean put(String key, String value);

    /** Returns the value stored under {@code key}, or throws {@link TableException}. */
    String get(String key);

    /** Whether {@code key} is in the table. */
    boolean has(String key);

    /** Removes {@code key}, or throws {@link TableException} when it is missing. */
    void delete(String key);

    /** Removes every entry, keeping the current capacity. */
    void clear();

    /** Layout lines: one per non-empty bucket (chaining) or occupied/tombstone slot (probing). */
    List<String> dumpLines();

    /** All entries sorted by key in Unicode code-point order. */
    List<Entry> entriesSorted();

    /** The load factor (size / capacity) in thousandths, rounded half up. */
    int loadThousandths();
}
