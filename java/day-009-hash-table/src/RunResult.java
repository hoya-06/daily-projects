import java.util.List;

/**
 * Day 9 — everything a finished run reports.
 *
 * @param strategy        strategy name ({@code chaining} or {@code probing})
 * @param capacity        final bucket count
 * @param size            final number of entries
 * @param peakSize        largest size reached during the run
 * @param loadThousandths load factor in thousandths (rounded half up)
 * @param operations      number of commands executed
 * @param puts            number of successful put commands
 * @param overwrites      number of puts that replaced an existing key
 * @param deletes         number of successful delete commands
 * @param lookups         number of get and has commands
 * @param resizes         number of growth rehashes
 * @param collisions      new-key puts whose home bucket/slot was occupied
 * @param probes          total nodes/slots examined
 * @param maxChain        chaining only: longest chain ever reached, else null
 * @param maxProbe        probing only: largest probe count of a search, else null
 * @param tombstones      probing only: current tombstones, else null
 * @param bucketsUsed     non-empty buckets (chaining) or occupied slots (probing)
 * @param entries         final entries sorted by key in code-point order
 * @param output          lines printed by output-producing commands, each ending in LF
 */
public record RunResult(String strategy, int capacity, int size, int peakSize,
        int loadThousandths, int operations, int puts, int overwrites, int deletes, int lookups,
        int resizes, int collisions, long probes, Integer maxChain, Integer maxProbe,
        Integer tombstones, int bucketsUsed, List<HashTable.Entry> entries, String output) {
}
