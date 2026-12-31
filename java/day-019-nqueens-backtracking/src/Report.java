/**
 * Day 19 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with {@code lastSolution}, which shows {@code -} until a {@code solve} finds
 * a solution (and after a board change, {@code clear} or a {@code solve} with
 * no solution), otherwise the column vector {@code [c0, c1, ...]}. The JSON
 * report is pretty-printed with the same fields; the absent solution is
 * {@code null}.
 */
public final class Report {

    /** Width of the key column in the stats report. */
    public static final int KEY_WIDTH = 20;

    private Report() {
        // utility class
    }

    private static String padKey(String key) {
        int width = key.codePointCount(0, key.length());
        StringBuilder out = new StringBuilder(key);
        for (int i = width; i < KEY_WIDTH; i++) {
            out.append(' ');
        }
        return out.toString();
    }

    private static String row(String key, String value) {
        return padKey(key) + "  " + value + "\n";
    }

    private static String solutionText(int[] solution) {
        return solution == null ? "-" : NQueens.formatSolution(solution);
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("operations", Long.toString(result.operations())));
        out.append(row("solves", Long.toString(result.solves())));
        out.append(row("counts", Long.toString(result.counts())));
        out.append(row("lists", Long.toString(result.lists())));
        out.append(row("nodesVisited", Long.toString(result.nodesVisited())));
        out.append(row("placements", Long.toString(result.placements())));
        out.append(row("backtracks", Long.toString(result.backtracks())));
        out.append(row("constraintChecks", Long.toString(result.constraintChecks())));
        out.append(row("solutionsFound", Long.toString(result.solutionsFound())));
        out.append(row("boardSize", Integer.toString(result.boardSize())));
        out.append(row("fixedQueens", Integer.toString(result.fixedQueens())));
        out.append(row("lastSolution", solutionText(result.lastSolution())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"solves\": ").append(result.solves()).append(",\n");
        out.append("  \"counts\": ").append(result.counts()).append(",\n");
        out.append("  \"lists\": ").append(result.lists()).append(",\n");
        out.append("  \"nodesVisited\": ").append(result.nodesVisited()).append(",\n");
        out.append("  \"placements\": ").append(result.placements()).append(",\n");
        out.append("  \"backtracks\": ").append(result.backtracks()).append(",\n");
        out.append("  \"constraintChecks\": ").append(result.constraintChecks()).append(",\n");
        out.append("  \"solutionsFound\": ").append(result.solutionsFound()).append(",\n");
        out.append("  \"boardSize\": ").append(result.boardSize()).append(",\n");
        out.append("  \"fixedQueens\": ").append(result.fixedQueens()).append(",\n");
        out.append("  \"lastSolution\": ").append(
                result.lastSolution() == null ? "null" : NQueens.formatSolution(result.lastSolution()))
                .append('\n');
        out.append("}\n");
        return out.toString();
    }
}
