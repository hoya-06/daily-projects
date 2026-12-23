import java.util.ArrayList;
import java.util.List;

/**
 * Day 11 — executing a parsed script against a binary heap.
 *
 * <p>Operations run in order and output-producing commands collect one line
 * each. A runtime failure (empty heap, missing key) throws
 * {@link ScriptException} at the position of the failing command; the partial
 * output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats entries as {@code [k1=v1, k2=v2]} ({@code []} when empty). */
    public static String formatEntries(List<KeyValue> entries) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < entries.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(entries.get(index).label());
        }
        return out.append(']').toString();
    }

    /**
     * Runs {@code ops} on a fresh heap and returns its outputs and statistics.
     *
     * @throws ScriptException when an operation fails at runtime
     */
    public static RunResult execute(List<Op> ops, String variant) throws ScriptException {
        BinaryHeap heap = new BinaryHeap(variant);
        List<String> lines = new ArrayList<>();
        int operations = 0;
        int pushes = 0;
        int pops = 0;
        int deletes = 0;
        int builds = 0;
        int sorts = 0;
        int peakSize = 0;

        for (Op op : ops) {
            try {
                switch (op.kind()) {
                    case "push" -> {
                        heap.push(op.key() == null ? "" : op.key(),
                                op.value() == null ? "" : op.value());
                        pushes++;
                    }
                    case "pop" -> {
                        lines.add(heap.pop().label());
                        pops++;
                    }
                    case "peek" -> lines.add(heap.peek().label());
                    case "size" -> lines.add(Integer.toString(heap.size()));
                    case "empty" -> lines.add(heap.size() == 0 ? "true" : "false");
                    case "clear" -> heap.clear();
                    case "contains" -> lines.add(
                            heap.contains(op.key() == null ? "" : op.key()) ? "true" : "false");
                    case "delete" -> {
                        heap.delete(op.key() == null ? "" : op.key());
                        deletes++;
                    }
                    case "build" -> {
                        heap.build(op.pairs());
                        builds++;
                    }
                    case "sort" -> {
                        lines.addAll(heap.sortLines());
                        sorts++;
                    }
                    case "dump" -> lines.addAll(heap.dumpLines());
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + op.kind() + "'.");
                }
            } catch (HeapException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }

            operations++;
            if (heap.size() > peakSize) {
                peakSize = heap.size();
            }
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(heap.variant(), heap.size(), peakSize, heap.capacity(), operations,
                pushes, pops, deletes, builds, sorts, heap.comparisons(), heap.swaps(),
                heap.siftUps(), heap.siftDowns(), heap.reallocations(), heap.entries(),
                output.toString());
    }
}
