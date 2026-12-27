import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Day 15 — directed weighted graph with Kahn's algorithm and critical path.
 *
 * <p>The graph is a sorted array (an {@code ArrayList}) of vertices kept
 * ascending by name in Unicode code-point order, each holding a list of
 * outgoing edges in insertion order. There is no hash map, no library heap
 * and no library graph: a vertex is found by binary search, so a vertex
 * index is the vertex's rank in code-point order.
 *
 * <p>Rules shared with the Python and C versions: {@code addVertex V}
 * rejects duplicates; {@code addEdge U V W} requires both vertices to exist
 * (first U, then V), rejects self-loops, keeps parallel edges in insertion
 * order and counts each of them in the in-degree of V; weights are
 * non-negative int64 values validated by the parser.
 *
 * <p>{@link #toposort()} runs Kahn's algorithm with a hand-written
 * array-backed binary min-heap of vertex indices, so the code-point-smallest
 * ready vertex is emitted at every step. A graph with a cycle reports the
 * vertices still holding an in-degree above zero, in code-point order, as
 * {@code cycle detected: [u, v, ...].}
 *
 * <p>{@link #schedule()} and {@link #criticalPath()} add a forward pass
 * ({@code earliest[v] = max(0, max_{u->v}(earliest[u] + w))}, checked 64-bit
 * addition, {@code earliest time overflow on edge 'U' -> 'V'.} on overflow),
 * a backward pass ({@code latest[u] = min(totalDuration, min_{u->v}(latest[v] - w))},
 * {@code slack[v] = latest[v] - earliest[v]}) and the deterministic
 * lexicographically smallest critical path: from the smallest critical
 * source (in-degree 0, slack 0) follow the smallest critical successor
 * (slack 0 and {@code earliest[U] + w == earliest[V]}) to a critical sink.
 */
public final class DagGraph {

    /** Largest weight and largest duration: 2^63 - 1. */
    public static final long MAX_WEIGHT = 9223372036854775807L;

    private static final class Edge {
        final String neighbor;
        final long weight;

        Edge(String neighbor, long weight) {
            this.neighbor = neighbor;
            this.weight = weight;
        }
    }

    private static final class Vertex {
        final String name;
        final List<Edge> edges = new ArrayList<>();

        Vertex(String name) {
            this.name = name;
        }
    }

    /**
     * Array-backed binary min-heap of vertex indices. The heap holds vertex
     * indices only; because the vertex array is sorted by name, index order
     * is Unicode code-point order. Exactly one comparison is counted per
     * sift-up iteration, and one for the right-vs-left choice plus one for
     * the best-vs-current test per sift-down iteration.
     */
    static final class MinHeap {
        final List<Integer> items = new ArrayList<>();
        long pushes;
        long pops;
        long comparisons;

        boolean isEmpty() {
            return items.isEmpty();
        }

        /** Appends {@code vertex} and sifts it up while it precedes its parent. */
        void push(int vertex) {
            pushes++;
            items.add(vertex);
            int index = items.size() - 1;
            while (index > 0) {
                int parent = (index - 1) / 2;
                comparisons++;
                int value = items.get(index);
                int parentValue = items.get(parent);
                if (!(value < parentValue)) {
                    break;
                }
                items.set(index, parentValue);
                items.set(parent, value);
                index = parent;
            }
        }

        /** Removes and returns the smallest vertex index (heap not empty). */
        int pop() {
            pops++;
            int top = items.get(0);
            int lastIndex = items.size() - 1;
            int last = items.remove(lastIndex);
            if (!items.isEmpty()) {
                items.set(0, last);
                int index = 0;
                int count = items.size();
                while (true) {
                    int left = 2 * index + 1;
                    if (left >= count) {
                        break;
                    }
                    int right = left + 1;
                    int best = left;
                    if (right < count) {
                        comparisons++;
                        if (items.get(right) < items.get(left)) {
                            best = right;
                        }
                    }
                    comparisons++;
                    if (!(items.get(best) < items.get(index))) {
                        break;
                    }
                    int current = items.get(index);
                    int bestValue = items.get(best);
                    items.set(index, bestValue);
                    items.set(best, current);
                    index = best;
                }
            }
            return top;
        }
    }

    private record KahnResult(int[] order, int[] inDegree) {
    }

    private record ScheduleResult(int[] order, int[] inDegree, long[] earliest,
            long[] latest, long[] slack, long duration) {
    }

    private final List<Vertex> vertices = new ArrayList<>();
    private int edgeCount;

    // Cumulative counters (kept across clear).
    private long adds;
    private long topoRuns;
    private long scheduleRuns;
    private long criticalRuns;
    private long heapPushes;
    private long heapPops;
    private long comparisons;
    private long edgesExamined;

    // Results of the most recent run (reset by clear).
    private Long lastDuration;
    private List<String> lastOrder;
    private List<String> lastCriticalPath;

    /** Formats vertex names as {@code [a, b]} ({@code []} when empty). */
    public static String formatNames(List<String> names) {
        return "[" + String.join(", ", names) + "]";
    }

    public int vertexCount() {
        return vertices.size();
    }

    public int edgeCount() {
        return edgeCount;
    }

    public long adds() {
        return adds;
    }

    public long topoRuns() {
        return topoRuns;
    }

    public long scheduleRuns() {
        return scheduleRuns;
    }

    public long criticalRuns() {
        return criticalRuns;
    }

    public long heapPushes() {
        return heapPushes;
    }

    public long heapPops() {
        return heapPops;
    }

    public long comparisons() {
        return comparisons;
    }

    public long edgesExamined() {
        return edgesExamined;
    }

    public Long lastDuration() {
        return lastDuration;
    }

    public List<String> lastOrder() {
        return lastOrder;
    }

    public List<String> lastCriticalPath() {
        return lastCriticalPath;
    }

    // -- vertex lookup ------------------------------------------------------

    private int lowerBound(String name) {
        int low = 0;
        int high = vertices.size();
        while (low < high) {
            int middle = (low + high) >>> 1;
            if (KeyOrder.compare(vertices.get(middle).name, name) < 0) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return low;
    }

    private int findVertex(String name) {
        int at = lowerBound(name);
        if (at < vertices.size() && KeyOrder.compare(vertices.get(at).name, name) == 0) {
            return at;
        }
        return -1;
    }

    private int requireVertex(String name) {
        int index = findVertex(name);
        if (index < 0) {
            throw new DagException("vertex '" + name + "' does not exist.");
        }
        return index;
    }

    // -- mutation -----------------------------------------------------------

    /** Adds an isolated vertex; an existing name is a runtime error. */
    public void addVertex(String name) {
        int at = lowerBound(name);
        if (at < vertices.size() && KeyOrder.compare(vertices.get(at).name, name) == 0) {
            throw new DagException("vertex '" + name + "' already exists.");
        }
        vertices.add(at, new Vertex(name));
        adds++;
    }

    /**
     * Adds an arc {@code fromName -> toName}; both vertices must exist.
     * Self-loops are rejected and parallel edges are kept in insertion order.
     */
    public void addEdge(String fromName, String toName, long weight) {
        int fromIndex = requireVertex(fromName);
        int toIndex = requireVertex(toName);
        if (fromIndex == toIndex) {
            throw new DagException("self-loop on '" + fromName + "' is not allowed.");
        }
        vertices.get(fromIndex).edges.add(new Edge(toName, weight));
        edgeCount++;
        adds++;
    }

    /** Drops vertices, edges and last-run results; counters stay. */
    public void clear() {
        vertices.clear();
        edgeCount = 0;
        lastDuration = null;
        lastOrder = null;
        lastCriticalPath = null;
    }

    // -- queries ------------------------------------------------------------

    public int queryVertices() {
        return vertices.size();
    }

    public int queryEdges() {
        return edgeCount;
    }

    public boolean queryEmpty() {
        return vertices.isEmpty();
    }

    /** One line per vertex in code-point order: {@code name: [n(w), ...]}. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (Vertex vertex : vertices) {
            StringBuilder row = new StringBuilder();
            row.append(vertex.name).append(": [");
            for (int index = 0; index < vertex.edges.size(); index++) {
                if (index > 0) {
                    row.append(", ");
                }
                Edge edge = vertex.edges.get(index);
                row.append(edge.neighbor).append('(').append(edge.weight).append(')');
            }
            row.append(']');
            lines.add(row.toString());
        }
        return lines;
    }

    // -- Kahn's algorithm ---------------------------------------------------

    private KahnResult kahn() {
        int count = vertices.size();
        int[] inDegree = new int[count];
        int[] original = new int[count];
        for (int u = 0; u < count; u++) {
            for (Edge edge : vertices.get(u).edges) {
                int v = findVertex(edge.neighbor);
                inDegree[v]++;
                original[v]++;
                edgesExamined++;
            }
        }

        MinHeap heap = new MinHeap();
        int[] order = new int[count];
        int size = 0;
        try {
            for (int v = 0; v < count; v++) {
                if (inDegree[v] == 0) {
                    heap.push(v);
                }
            }
            while (!heap.isEmpty()) {
                int u = heap.pop();
                order[size++] = u;
                for (Edge edge : vertices.get(u).edges) {
                    int v = findVertex(edge.neighbor);
                    edgesExamined++;
                    inDegree[v]--;
                    if (inDegree[v] == 0) {
                        heap.push(v);
                    }
                }
            }
        } finally {
            heapPushes += heap.pushes;
            heapPops += heap.pops;
            comparisons += heap.comparisons;
        }

        if (size < count) {
            StringBuilder message = new StringBuilder("cycle detected: [");
            boolean first = true;
            for (int v = 0; v < count; v++) {
                if (inDegree[v] > 0) {
                    if (!first) {
                        message.append(", ");
                    }
                    message.append(vertices.get(v).name);
                    first = false;
                }
            }
            message.append("].");
            throw new DagException(message.toString());
        }
        return new KahnResult(Arrays.copyOf(order, size), original);
    }

    // -- topological order / schedule / critical path ------------------------

    /** Runs Kahn's algorithm and returns the order as {@code [a, b, c]}. */
    public String toposort() {
        topoRuns++;
        KahnResult result = kahn();
        List<String> names = new ArrayList<>(result.order().length);
        for (int v : result.order()) {
            names.add(vertices.get(v).name);
        }
        lastOrder = names;
        return formatNames(names);
    }

    private ScheduleResult scheduled() {
        KahnResult linear = kahn();
        int[] order = linear.order();
        int count = vertices.size();

        long[] earliest = new long[count];
        for (int u : order) {
            long base = earliest[u];
            String uName = vertices.get(u).name;
            for (Edge edge : vertices.get(u).edges) {
                edgesExamined++;
                if (base > MAX_WEIGHT - edge.weight) {
                    throw new DagException("earliest time overflow on edge '"
                            + uName + "' -> '" + edge.neighbor + "'.");
                }
                long candidate = base + edge.weight;
                int v = findVertex(edge.neighbor);
                if (candidate > earliest[v]) {
                    earliest[v] = candidate;
                }
            }
        }

        long duration = 0;
        for (int v = 0; v < count; v++) {
            if (earliest[v] > duration) {
                duration = earliest[v];
            }
        }

        long[] latest = new long[count];
        Arrays.fill(latest, duration);
        for (int position = order.length - 1; position >= 0; position--) {
            int u = order[position];
            long current = latest[u];
            for (Edge edge : vertices.get(u).edges) {
                edgesExamined++;
                int v = findVertex(edge.neighbor);
                long candidate = latest[v] - edge.weight;
                if (candidate < current) {
                    current = candidate;
                }
            }
            latest[u] = current;
        }

        long[] slack = new long[count];
        for (int v = 0; v < count; v++) {
            slack[v] = latest[v] - earliest[v];
        }
        return new ScheduleResult(order, linear.inDegree(), earliest, latest, slack, duration);
    }

    /** Per-vertex earliest, latest and slack in topological order. */
    public List<String> schedule() {
        scheduleRuns++;
        ScheduleResult result = scheduled();
        List<String> orderNames = new ArrayList<>(result.order().length);
        List<String> lines = new ArrayList<>(result.order().length);
        for (int v : result.order()) {
            String name = vertices.get(v).name;
            orderNames.add(name);
            lines.add(name + ": earliest=" + result.earliest()[v]
                    + ", latest=" + result.latest()[v]
                    + ", slack=" + result.slack()[v]);
        }
        lastDuration = result.duration();
        lastOrder = orderNames;
        return lines;
    }

    /** The deterministic critical path as {@code [a, b, c] = D}. */
    public String criticalPath() {
        criticalRuns++;
        ScheduleResult result = scheduled();
        int[] order = result.order();
        int[] inDegree = result.inDegree();
        long[] earliest = result.earliest();
        long[] slack = result.slack();
        long duration = result.duration();

        List<String> orderNames = new ArrayList<>(order.length);
        for (int v : order) {
            orderNames.add(vertices.get(v).name);
        }
        lastDuration = duration;
        lastOrder = orderNames;

        int count = vertices.size();
        List<Integer> path = new ArrayList<>();
        int start = -1;
        for (int v = 0; v < count; v++) {
            if (inDegree[v] == 0 && slack[v] == 0) {
                start = v;
                break;
            }
        }
        if (start >= 0) {
            path.add(start);
            int current = start;
            while (true) {
                int best = -1;
                for (Edge edge : vertices.get(current).edges) {
                    edgesExamined++;
                    int v = findVertex(edge.neighbor);
                    if (slack[v] == 0 && earliest[current] + edge.weight == earliest[v]) {
                        if (best < 0 || v < best) {
                            best = v;
                        }
                    }
                }
                if (best < 0) {
                    break;
                }
                path.add(best);
                current = best;
            }
        }

        List<String> names = new ArrayList<>(path.size());
        for (int v : path) {
            names.add(vertices.get(v).name);
        }
        lastCriticalPath = names;
        return formatNames(names) + " = " + duration;
    }
}
