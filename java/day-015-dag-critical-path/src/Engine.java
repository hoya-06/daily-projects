import java.util.List;

/**
 * Day 15 — executing a parsed script against a DAG.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Operations run in
 * order and output-producing commands collect their lines. A runtime failure
 * (duplicate vertex, missing vertex, self-loop, cycle, earliest time
 * overflow) throws {@link ScriptException} at the position of the failing
 * command; the partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Runs {@code ops} on a fresh DAG and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        DagGraph graph = new DagGraph();
        StringBuilder output = new StringBuilder();
        long operations = 0;
        int peakVertices = 0;
        int peakEdges = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "addVertex" -> graph.addVertex(op.args().get(0));
                    case "addEdge" -> graph.addEdge(op.args().get(0), op.args().get(1), op.weight());
                    case "vertices" -> appendLine(output, Integer.toString(graph.queryVertices()));
                    case "edges" -> appendLine(output, Integer.toString(graph.queryEdges()));
                    case "empty" -> appendLine(output, graph.queryEmpty() ? "true" : "false");
                    case "clear" -> graph.clear();
                    case "toposort" -> appendLine(output, graph.toposort());
                    case "schedule" -> {
                        for (String line : graph.schedule()) {
                            appendLine(output, line);
                        }
                    }
                    case "criticalPath" -> appendLine(output, graph.criticalPath());
                    case "dump" -> {
                        for (String line : graph.dumpLines()) {
                            appendLine(output, line);
                        }
                    }
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (DagException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
            if (graph.vertexCount() > peakVertices) {
                peakVertices = graph.vertexCount();
            }
            if (graph.edgeCount() > peakEdges) {
                peakEdges = graph.edgeCount();
            }
        }

        return new RunResult(graph.vertexCount(), peakVertices, graph.edgeCount(), peakEdges,
                operations, graph.adds(), graph.topoRuns(), graph.scheduleRuns(),
                graph.criticalRuns(), graph.heapPushes(), graph.heapPops(),
                graph.comparisons(), graph.edgesExamined(), graph.lastDuration(),
                graph.lastOrder(), graph.lastCriticalPath(), output.toString());
    }

    private static void appendLine(StringBuilder out, String line) {
        out.append(line).append('\n');
    }
}
