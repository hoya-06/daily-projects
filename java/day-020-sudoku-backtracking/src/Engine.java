import java.util.ArrayList;
import java.util.List;

/**
 * Day 20 — executing a parsed script against a Sudoku solver.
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

    /** Formats candidate digits as {@code [1, 3, 7]} or {@code []}. */
    public static String formatCandidates(int[] digits) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < digits.length; index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(digits[index]);
        }
        return out.append(']').toString();
    }

    /** Runs {@code ops} on a fresh solver and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        Sudoku solver = new Sudoku();
        List<String> lines = new ArrayList<>();
        long operations = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "set" -> solver.setCell(op.row(), op.col(), op.value());
                    case "unset" -> solver.unsetCell(op.row(), op.col());
                    case "puzzle" -> solver.loadPuzzle(op.puzzle());
                    case "candidates" -> lines.add(formatCandidates(
                            solver.candidates(op.row(), op.col())));
                    case "solve" -> lines.addAll(solver.solve());
                    case "count" -> lines.addAll(solver.count(op.number()));
                    case "dump" -> lines.addAll(solver.dumpLines());
                    case "clear" -> solver.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (SudokuException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(operations, solver.solves(), solver.counts(),
                solver.nodesVisited(), solver.placements(), solver.backtracks(),
                solver.constraintChecks(), solver.solutionsFound(), solver.givenCount(),
                solver.emptyCells(), solver.lastSolution(), output.toString());
    }
}
