import java.util.ArrayList;
import java.util.List;

/**
 * Day 13 — executing a parsed script against a graph.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Operations run in
 * order and output-producing commands collect one line each. A runtime
 * failure (missing vertex or edge, duplicate vertex, self-loop, unreachable
 * target, weight sum overflow) throws {@link ScriptException} at the
 * position of the failing command; the partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats names as {@code [a, b]} ({@code []} when empty). */
    public static String formatNames(List<String> names) {
        return "[" + String.join(", ", names) + "]";
    }

    /** Formats adjacency entries as {@code [u(w), v(w)]} ({@code []} when empty). */
    public static String formatNeighbors(List<Graph.Edge> edges) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < edges.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            Graph.Edge edge = edges.get(index);
            out.append(edge.neighbor()).append('(').append(edge.weight()).append(')');
        }
        return out.append(']').toString();
    }

    /** Formats components as {@code [[a, b], [c]]} ({@code []} when empty). */
    public static String formatComponents(List<List<String>> components) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < components.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(formatNames(components.get(index)));
        }
        return out.append(']').toString();
    }

    /** Formats distances as {@code [a=0, b=3, c=inf]} in vertex order. */
    public static String formatDistances(List<Graph.Distance> distances) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < distances.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            Graph.Distance distance = distances.get(index);
            out.append(distance.name()).append('=')
                    .append(distance.reachable() ? Long.toString(distance.value()) : "inf");
        }
        return out.append(']').toString();
    }

    /** Formats a shortest path as {@code [a, b, d] = 4}. */
    public static String formatPath(Graph.Path path) {
        return formatNames(path.names()) + " = " + path.total();
    }

    /**
     * Runs {@code ops} on a fresh graph and returns its outputs and statistics.
     *
     * @throws ScriptException when an operation fails at runtime
     */
    public static RunResult execute(List<Op> ops, String variant) throws ScriptException {
        Graph graph = new Graph(variant);
        List<String> lines = new ArrayList<>();
        int operations = 0;
        int peakVertices = 0;
        int peakEdges = 0;

        for (Op op : ops) {
            List<String> args = op.args();
            try {
                switch (op.kind()) {
                    case "addVertex" -> graph.addVertex(args.get(0));
                    case "addEdge" -> graph.addEdge(args.get(0), args.get(1), op.weight());
                    case "removeEdge" -> graph.removeEdge(args.get(0), args.get(1));
                    case "hasEdge" -> lines.add(graph.hasEdge(args.get(0), args.get(1))
                            ? "true" : "false");
                    case "neighbors" -> lines.add(formatNeighbors(graph.neighbors(args.get(0))));
                    case "degree" -> lines.add(Integer.toString(graph.degree(args.get(0))));
                    case "vertices" -> lines.add(Integer.toString(graph.queryVertices()));
                    case "edges" -> lines.add(Integer.toString(graph.queryEdges()));
                    case "empty" -> lines.add(graph.queryEmpty() ? "true" : "false");
                    case "clear" -> graph.clear();
                    case "bfs" -> lines.add(formatNames(graph.bfs(args.get(0))));
                    case "dfs" -> lines.add(formatNames(graph.dfs(args.get(0))));
                    case "connected" -> lines.add(graph.connected(args.get(0), args.get(1))
                            ? "true" : "false");
                    case "components" -> lines.add(formatComponents(graph.components()));
                    case "distances" -> lines.add(formatDistances(graph.distances(args.get(0))));
                    case "shortestPath" -> lines.add(formatPath(
                            graph.shortestPath(args.get(0), args.get(1))));
                    case "dump" -> lines.addAll(graph.dumpLines());
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + op.kind() + "'.");
                }
            } catch (GraphException e) {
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

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(graph.variant(), graph.vertexCount(), peakVertices,
                graph.edgeCount(), peakEdges, operations, graph.adds(), graph.removes(),
                graph.lookups(), graph.traversals(), graph.dijkstraRuns(), graph.relaxations(),
                graph.heapPushes(), graph.heapPops(), graph.vertexNames(), output.toString());
    }
}
