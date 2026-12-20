import java.util.ArrayList;
import java.util.List;

/**
 * Day 8 — executing a parsed script against a deque backend.
 *
 * <p>Operations run in order and output-producing commands collect one line
 * each. A runtime failure (underflow, capacity limit, out-of-range index)
 * throws {@link ScriptException} at the position of the failing command; the
 * partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats values as {@code [a, b, c]} ({@code []} when empty). */
    public static String formatContents(List<String> values) {
        return "[" + String.join(", ", values) + "]";
    }

    /** Creates the backend named {@code array} or {@code list}. */
    public static DequeBackend makeBackend(String backend, Integer limit) {
        if (backend.equals("array")) {
            return new CircularArrayBackend(limit);
        }
        if (backend.equals("list")) {
            return new LinkedBackend(limit);
        }
        throw new IllegalArgumentException("unknown backend '" + backend + "'");
    }

    /**
     * Runs {@code ops} on a fresh deque and returns its outputs and statistics.
     *
     * @throws ScriptException when an operation fails at runtime
     */
    public static RunResult execute(List<Op> ops, String backend, Integer limit)
            throws ScriptException {
        DequeBackend deque = makeBackend(backend, limit);
        List<String> lines = new ArrayList<>();
        int operations = 0;
        int pushes = 0;
        int pops = 0;
        int peakSize = 0;

        for (Op op : ops) {
            try {
                switch (op.kind()) {
                    case "push_front" -> {
                        deque.pushFront(op.value() == null ? "" : op.value());
                        pushes++;
                    }
                    case "push_back" -> {
                        deque.pushBack(op.value() == null ? "" : op.value());
                        pushes++;
                    }
                    case "pop_front" -> {
                        lines.add(deque.popFront());
                        pops++;
                    }
                    case "pop_back" -> {
                        lines.add(deque.popBack());
                        pops++;
                    }
                    case "peek_front" -> lines.add(deque.peekFront());
                    case "peek_back" -> lines.add(deque.peekBack());
                    case "get" -> lines.add(deque.get(op.index() == null ? 0 : op.index()));
                    case "size" -> lines.add(Integer.toString(deque.size()));
                    case "empty" -> lines.add(deque.isEmpty() ? "true" : "false");
                    case "clear" -> deque.clear();
                    case "dump" -> lines.add(formatContents(deque.values()));
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + op.kind() + "'.");
                }
            } catch (DequeException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }

            operations++;
            if (deque.size() > peakSize) {
                peakSize = deque.size();
            }
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(deque.backendName(), deque.capacity(), deque.limit(), deque.size(),
                peakSize, operations, pushes, pops, deque.reallocations(), deque.nodes(),
                deque.values(), output.toString());
    }
}
