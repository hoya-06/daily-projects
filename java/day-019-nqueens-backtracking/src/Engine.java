import java.util.ArrayList;
import java.util.List;

/**
 * Day 19 — executing a parsed script against an N-Queens solver.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Execution walks the
 * operations in order, collecting the lines output-producing commands print.
 * A runtime failure raises {@link ScriptException} at the position of the
 * failing command, and no partial output is returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Runs {@code ops} on a fresh solver and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        NQueens solver = new NQueens();
        List<String> lines = new ArrayList<>();
        long operations = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "size" -> solver.setSize(op.number());
                    case "place" -> solver.place(op.row(), op.col());
                    case "remove" -> solver.remove(op.row(), op.col());
                    case "solve" -> lines.addAll(solver.solve());
                    case "count" -> lines.addAll(solver.count());
                    case "list" -> lines.addAll(solver.listSolutions(op.number()));
                    case "dump" -> lines.addAll(solver.dumpLines());
                    case "clear" -> solver.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (NQueensException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(operations, solver.solves(), solver.counts(), solver.lists(),
                solver.nodesVisited(), solver.placements(), solver.backtracks(),
                solver.constraintChecks(), solver.solutionsFound(), solver.size(),
                solver.fixedCount(), solver.lastSolution(), output.toString());
    }
}
