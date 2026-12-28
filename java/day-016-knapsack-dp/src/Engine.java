import java.util.List;

/**
 * Day 16 — executing a parsed script against a knapsack catalog.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Operations run in
 * order and output-producing commands collect their lines. A runtime failure
 * (duplicate item, missing item, DP table too large, table output too large,
 * value overflow) throws {@link ScriptException} at the position of the
 * failing command; the partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Runs {@code ops} on a fresh catalog and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        Knapsack knapsack = new Knapsack();
        StringBuilder output = new StringBuilder();
        long operations = 0;
        int peakItems = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "add" -> knapsack.add(op.args().get(0), op.weight(), op.value());
                    case "remove" -> knapsack.remove(op.args().get(0));
                    case "solve" -> appendLine(output, knapsack.solve(op.capacity()));
                    case "table" -> {
                        for (String line : knapsack.table(op.capacity())) {
                            appendLine(output, line);
                        }
                    }
                    case "items" -> appendLine(output, knapsack.queryItems());
                    case "size" -> appendLine(output, Integer.toString(knapsack.querySize()));
                    case "empty" -> appendLine(output, knapsack.queryEmpty() ? "true" : "false");
                    case "dump" -> {
                        for (String line : knapsack.dumpLines()) {
                            appendLine(output, line);
                        }
                    }
                    case "clear" -> knapsack.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (KnapException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
            if (knapsack.itemCount() > peakItems) {
                peakItems = knapsack.itemCount();
            }
        }

        return new RunResult(knapsack.itemCount(), peakItems, operations, knapsack.adds(),
                knapsack.removes(), knapsack.solves(), knapsack.dpCells(),
                knapsack.transitions(), knapsack.comparisons(), knapsack.lastCapacity(),
                knapsack.lastValue(), knapsack.lastWeight(), knapsack.lastChosen(),
                output.toString());
    }

    private static void appendLine(StringBuilder out, String line) {
        out.append(line).append('\n');
    }
}
