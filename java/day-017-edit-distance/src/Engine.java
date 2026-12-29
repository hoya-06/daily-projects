import java.util.List;

/**
 * Day 17 — executing a parsed script against an edit-distance solver.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Operations run in
 * order and output-producing commands collect their lines. A runtime failure
 * (DP table too large, table output too large) throws {@link ScriptException}
 * at the position of the failing command; the partial output is never
 * returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Runs {@code ops} on a fresh solver and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        EditDistance solver = new EditDistance();
        StringBuilder output = new StringBuilder();
        long operations = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "setA" -> solver.setA(op.args().isEmpty() ? null : op.args().get(0));
                    case "setB" -> solver.setB(op.args().isEmpty() ? null : op.args().get(0));
                    case "clearA" -> solver.clearA();
                    case "clearB" -> solver.clearB();
                    case "costs" -> solver.setCosts(op.ins(), op.dele(), op.sub());
                    case "distance" -> appendLine(output, solver.distance());
                    case "align" -> {
                        for (String line : solver.align()) {
                            appendLine(output, line);
                        }
                    }
                    case "ops" -> {
                        for (String line : solver.opsLines()) {
                            appendLine(output, line);
                        }
                    }
                    case "table" -> {
                        for (String line : solver.table()) {
                            appendLine(output, line);
                        }
                    }
                    case "dump" -> {
                        for (String line : solver.dumpLines()) {
                            appendLine(output, line);
                        }
                    }
                    case "clear" -> solver.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (EditException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
        }

        return new RunResult(operations, solver.runs(), solver.dpCells(), solver.comparisons(),
                solver.matches(), solver.substitutions(), solver.deletions(), solver.insertions(),
                solver.lastDistance(), solver.lenA(), solver.lenB(), output.toString());
    }

    private static void appendLine(StringBuilder out, String line) {
        out.append(line).append('\n');
    }
}
