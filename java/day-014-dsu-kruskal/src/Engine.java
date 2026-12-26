import java.util.List;

/**
 * Day 14 — executing a parsed script against a disjoint-set union.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Operations run in
 * order and output-producing commands collect one line each. A runtime
 * failure (duplicate vertex, missing vertex, self-loop, total weight
 * overflow) throws {@link ScriptException} at the position of the failing
 * command; the partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats components as {@code [[a, b], [c]]} ({@code []} when empty). */
    public static String formatComponents(List<List<String>> components) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < components.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append('[').append(String.join(", ", components.get(index))).append(']');
        }
        return out.append(']').toString();
    }

    /** Runs {@code ops} on a fresh disjoint-set union and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        DisjointSetUnion dsu = new DisjointSetUnion();
        StringBuilder output = new StringBuilder();
        long operations = 0;
        int peakVertices = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "add" -> dsu.add(op.args().get(0));
                    case "union" -> dsu.union(op.args().get(0), op.args().get(1));
                    case "find" -> appendLine(output, dsu.find(op.args().get(0)));
                    case "same" -> appendLine(output,
                            dsu.same(op.args().get(0), op.args().get(1)) ? "true" : "false");
                    case "size" -> appendLine(output, Integer.toString(dsu.sizeOf(op.args().get(0))));
                    case "components" -> appendLine(output, formatComponents(dsu.components()));
                    case "edge" -> dsu.addEdge(op.args().get(0), op.args().get(1), op.weight());
                    case "mst" -> appendLine(output, dsu.mst());
                    case "dump" -> {
                        for (String line : dsu.dumpLines()) {
                            appendLine(output, line);
                        }
                    }
                    case "clear" -> dsu.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (DsuException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
            if (dsu.vertexCount() > peakVertices) {
                peakVertices = dsu.vertexCount();
            }
        }

        return new RunResult(dsu.vertexCount(), peakVertices, dsu.edgeCount(),
                dsu.componentCount(), operations, dsu.adds(), dsu.unions(), dsu.noops(),
                dsu.finds(), dsu.findSteps(), dsu.pathCompressions(), dsu.mstRuns(),
                dsu.sorts(), dsu.comparisons(), dsu.edgesExamined(), dsu.edgesAccepted(),
                dsu.lastMstWeight(), output.toString());
    }

    private static void appendLine(StringBuilder out, String line) {
        out.append(line).append('\n');
    }
}
