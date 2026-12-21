import java.util.ArrayList;
import java.util.List;

/**
 * Day 9 — executing a parsed script against a hash table.
 *
 * <p>Operations run in order and output-producing commands collect one line
 * each. A runtime failure (a missing key, the maximum capacity) throws
 * {@link ScriptException} at the position of the failing command; the
 * partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats a load factor given in thousandths as {@code 0.375}. */
    public static String formatLoadFactor(int thousandths) {
        int whole = thousandths / 1000;
        int fraction = thousandths % 1000;
        String digits = Integer.toString(fraction);
        StringBuilder out = new StringBuilder();
        out.append(whole).append('.');
        for (int i = digits.length(); i < 3; i++) {
            out.append('0');
        }
        out.append(digits);
        return out.toString();
    }

    /** Formats keys as {@code [a, b, c]} ({@code []} when empty). */
    public static String formatKeys(List<HashTable.Entry> entries) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < entries.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(entries.get(index).key());
        }
        return out.append(']').toString();
    }

    /** Formats entries as {@code [a=1, b=2]} ({@code []} when empty). */
    public static String formatEntries(List<HashTable.Entry> entries) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < entries.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(entries.get(index).key()).append('=').append(entries.get(index).value());
        }
        return out.append(']').toString();
    }

    /** Creates the table for {@code chaining} or {@code probing}. */
    public static HashTable makeTable(String strategy, Integer initialCapacity) {
        if (strategy.equals("chaining")) {
            return new ChainingTable(initialCapacity == null
                    ? ChainingTable.INITIAL_CAPACITY : initialCapacity);
        }
        if (strategy.equals("probing")) {
            return new ProbingTable(initialCapacity == null
                    ? ProbingTable.INITIAL_CAPACITY : initialCapacity);
        }
        throw new IllegalArgumentException("unknown strategy '" + strategy + "'");
    }

    /**
     * Runs {@code ops} on a fresh hash table and returns its outputs and statistics.
     *
     * @throws ScriptException when an operation fails at runtime
     */
    public static RunResult execute(List<Op> ops, String strategy, Integer initialCapacity)
            throws ScriptException {
        HashTable table = makeTable(strategy, initialCapacity);
        List<String> lines = new ArrayList<>();
        int operations = 0;
        int puts = 0;
        int overwrites = 0;
        int deletes = 0;
        int lookups = 0;
        int peakSize = 0;

        for (Op op : ops) {
            try {
                switch (op.kind()) {
                    case "put" -> {
                        boolean replaced = table.put(op.key() == null ? "" : op.key(),
                                op.value() == null ? "" : op.value());
                        puts++;
                        if (replaced) {
                            overwrites++;
                        }
                    }
                    case "get" -> {
                        lines.add(table.get(op.key() == null ? "" : op.key()));
                        lookups++;
                    }
                    case "has" -> {
                        lines.add(table.has(op.key() == null ? "" : op.key())
                                ? "true" : "false");
                        lookups++;
                    }
                    case "delete" -> {
                        table.delete(op.key() == null ? "" : op.key());
                        deletes++;
                    }
                    case "hash" -> lines.add(Hashing.formatHash(
                            Hashing.fnv1a64(op.key() == null ? "" : op.key())));
                    case "size" -> lines.add(Integer.toString(table.size()));
                    case "empty" -> lines.add(table.size() == 0 ? "true" : "false");
                    case "clear" -> table.clear();
                    case "keys" -> lines.add(formatKeys(table.entriesSorted()));
                    case "load" -> lines.add(formatLoadFactor(table.loadThousandths()));
                    case "dump" -> lines.addAll(table.dumpLines());
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + op.kind() + "'.");
                }
            } catch (TableException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }

            operations++;
            if (table.size() > peakSize) {
                peakSize = table.size();
            }
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(table.strategyName(), table.capacity(), table.size(), peakSize,
                table.loadThousandths(), operations, puts, overwrites, deletes, lookups,
                table.resizes(), table.collisions(), table.probes(), table.maxChain(),
                table.maxProbe(), table.tombstones(), table.bucketsUsed(), table.entriesSorted(),
                output.toString());
    }
}
