import java.util.ArrayList;
import java.util.List;

/**
 * Day 13 — a weighted graph built from scratch with sorted adjacency lists.
 *
 * <p>The graph is a sorted array of vertices, each holding a sorted array of
 * outgoing edges {@code (neighbor name, weight)} ordered by neighbour name in
 * Unicode code-point order ({@link KeyOrder}). There is no {@code HashMap}
 * and no library graph: a vertex is found by binary search over the vertex
 * list, an edge by binary search over a vertex's edge list, and every
 * traversal walks the edges in that sorted order — so Python, Java and C
 * build the same structure, visit the same vertices in the same order and
 * produce the same counters byte for byte.
 *
 * <p>Two variants exist behind {@code --variant}:
 * <ul>
 *   <li>{@code undirected} (default) — {@code addEdge U V W} stores one edge
 *       counted once in {@code edges} and one adjacency entry in each of
 *       {@code U} and {@code V}; {@code degree V} is the number of adjacent
 *       vertices.</li>
 *   <li>{@code directed} — {@code addEdge U V W} stores one arc
 *       {@code U -> V} counted once in {@code edges}; {@code degree V} is the
 *       out-degree. {@code neighbors}, {@code bfs}, {@code dfs},
 *       {@code connected} and the Dijkstra commands follow outgoing arcs
 *       only, while {@code components} reports weakly connected components
 *       (each arc is treated as connecting its two endpoints).</li>
 * </ul>
 *
 * <p>Rules shared by both variants:
 * <ul>
 *   <li>Weights are non-negative signed 64-bit integers (0 to
 *       9223372036854775807). Self-loops are rejected with
 *       {@code self-loop on 'U' is not allowed.}; {@code addEdge} on an
 *       existing edge replaces its weight and creates missing endpoints
 *       automatically.</li>
 *   <li>Dijkstra's algorithm uses a hand-written binary min-heap (no
 *       {@code PriorityQueue}): an array-backed complete binary tree of
 *       {@code (distance, vertex index)} entries ordered by distance then by
 *       vertex index (the vertex array is sorted by name, so index order is
 *       code-point order). Entries are pushed lazily on every strict
 *       improvement; a popped entry for an already-settled vertex is stale
 *       and skipped. Edges are relaxed in sorted neighbour order and only a
 *       strict improvement updates a distance or predecessor, so ties are
 *       deterministic: the smaller vertex name is settled first and the
 *       first equal-cost path found wins.</li>
 *   <li>Counter rules: {@code adds} — successful {@code addVertex} and
 *       {@code addEdge} commands; {@code removes} — successful
 *       {@code removeEdge} commands; {@code lookups} — {@code hasEdge},
 *       {@code neighbors}, {@code degree}, {@code vertices}, {@code edges}
 *       and {@code empty}; {@code traversals} — {@code bfs}, {@code dfs},
 *       {@code connected} and {@code components}; {@code dijkstraRuns} —
 *       {@code distances} and {@code shortestPath}; {@code relaxations} —
 *       every outgoing edge examined from a settled vertex;
 *       {@code heapPushes} / {@code heapPops} — every entry pushed into and
 *       popped from the binary min-heap (stale pops included).</li>
 * </ul>
 */
public final class Graph {

    /** The two graph variants accepted by {@code --variant}. */
    public static final String UNDIRECTED = "undirected";
    public static final String DIRECTED = "directed";

    /** Largest weight and largest distance: 2^63 - 1. */
    public static final long MAX_WEIGHT = Long.MAX_VALUE;

    /** One outgoing edge: a neighbour's name and its weight. */
    public record Edge(String neighbor, long weight) {
    }

    /** A vertex: its name and its sorted outgoing edges. */
    static final class Vertex {
        private final String name;
        private final List<Edge> edges = new ArrayList<>();

        Vertex(String name) {
            this.name = name;
        }
    }

    /** One distance result: reachable is false when the vertex is unreachable. */
    public record Distance(String name, long value, boolean reachable) {
    }

    /** One shortest path and its total weight. */
    public record Path(List<String> names, long total) {
    }

    /**
     * Array-backed binary min-heap of {@code (distance, vertex index)} pairs.
     *
     * <p>Entries compare by distance first, then by vertex index — which is
     * the vertex's code-point rank, because the vertex array is kept sorted by
     * name. That tie-break makes heap order fully deterministic.
     */
    static final class MinHeap {
        record Entry(long distance, int vertex) {
        }

        private final List<Entry> items = new ArrayList<>();

        private static boolean less(Entry left, Entry right) {
            if (left.distance != right.distance) {
                return left.distance < right.distance;
            }
            return left.vertex < right.vertex;
        }

        boolean isEmpty() {
            return items.isEmpty();
        }

        void push(long distance, int vertex) {
            items.add(new Entry(distance, vertex));
            int index = items.size() - 1;
            while (index > 0) {
                int parent = (index - 1) / 2;
                if (!less(items.get(index), items.get(parent))) {
                    break;
                }
                Entry swap = items.get(index);
                items.set(index, items.get(parent));
                items.set(parent, swap);
                index = parent;
            }
        }

        Entry pop() {
            Entry top = items.get(0);
            Entry last = items.remove(items.size() - 1);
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
                    if (right < count && less(items.get(right), items.get(left))) {
                        best = right;
                    }
                    if (!less(items.get(best), items.get(index))) {
                        break;
                    }
                    Entry swap = items.get(index);
                    items.set(index, items.get(best));
                    items.set(best, swap);
                    index = best;
                }
            }
            return top;
        }
    }

    private final String variant;
    private final List<Vertex> vertices = new ArrayList<>();
    private int edgeCount;
    private long adds;
    private long removes;
    private long lookups;
    private long traversals;
    private long dijkstraRuns;
    private long relaxations;
    private long heapPushes;
    private long heapPops;

    public Graph(String variant) {
        if (!UNDIRECTED.equals(variant) && !DIRECTED.equals(variant)) {
            throw new IllegalArgumentException("unknown variant '" + variant + "'");
        }
        this.variant = variant;
    }

    public Graph() {
        this(UNDIRECTED);
    }

    public String variant() {
        return variant;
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

    public long removes() {
        return removes;
    }

    public long lookups() {
        return lookups;
    }

    public long traversals() {
        return traversals;
    }

    public long dijkstraRuns() {
        return dijkstraRuns;
    }

    public long relaxations() {
        return relaxations;
    }

    public long heapPushes() {
        return heapPushes;
    }

    public long heapPops() {
        return heapPops;
    }

    /** Every vertex name in code-point order (no counters change). */
    public List<String> vertexNames() {
        List<String> names = new ArrayList<>();
        for (Vertex vertex : vertices) {
            names.add(vertex.name);
        }
        return names;
    }

    // -- lookup helpers ------------------------------------------------------

    /** First index whose name is not below {@code name}. */
    private int vertexIndex(String name) {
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

    private boolean vertexMatches(int index, String name) {
        return index < vertices.size() && KeyOrder.compare(vertices.get(index).name, name) == 0;
    }

    private int requireVertex(String name) {
        int index = vertexIndex(name);
        if (!vertexMatches(index, name)) {
            throw new GraphException("vertex '" + name + "' not found.");
        }
        return index;
    }

    private static int edgeIndex(Vertex vertex, String neighbor) {
        List<Edge> edges = vertex.edges;
        int low = 0;
        int high = edges.size();
        while (low < high) {
            int middle = (low + high) >>> 1;
            if (KeyOrder.compare(edges.get(middle).neighbor(), neighbor) < 0) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return low;
    }

    private static boolean edgeMatches(Vertex vertex, int index, String neighbor) {
        return index < vertex.edges.size()
                && KeyOrder.compare(vertex.edges.get(index).neighbor(), neighbor) == 0;
    }

    private int ensureVertex(String name) {
        int index = vertexIndex(name);
        if (!vertexMatches(index, name)) {
            vertices.add(index, new Vertex(name));
        }
        return index;
    }

    /** Adds or replaces an edge; returns whether a new edge was created. */
    private boolean setEdge(int vertexIndex, String neighbor, long weight) {
        Vertex vertex = vertices.get(vertexIndex);
        int index = edgeIndex(vertex, neighbor);
        if (edgeMatches(vertex, index, neighbor)) {
            vertex.edges.set(index, new Edge(neighbor, weight));
            return false;
        }
        vertex.edges.add(index, new Edge(neighbor, weight));
        return true;
    }

    // -- mutation ------------------------------------------------------------

    /** Adds an isolated vertex; an existing name is a runtime error. */
    public void addVertex(String name) {
        int index = vertexIndex(name);
        if (vertexMatches(index, name)) {
            throw new GraphException("vertex '" + name + "' already exists.");
        }
        vertices.add(index, new Vertex(name));
        adds++;
    }

    /** Adds an edge or replaces its weight; missing endpoints are created. */
    public void addEdge(String fromName, String toName, long weight) {
        if (fromName.equals(toName)) {
            throw new GraphException("self-loop on '" + fromName + "' is not allowed.");
        }
        ensureVertex(fromName);
        ensureVertex(toName);
        // Look the indices up again: inserting the second endpoint may have
        // shifted the first one inside the sorted vertex list.
        int fromIndex = vertexIndex(fromName);
        int toIndex = vertexIndex(toName);
        boolean created = setEdge(fromIndex, toName, weight);
        if (!DIRECTED.equals(variant)) {
            setEdge(toIndex, fromName, weight);
        }
        if (created) {
            edgeCount++;
        }
        adds++;
    }

    /** Removes the edge; a missing edge is a runtime error. */
    public void removeEdge(String fromName, String toName) {
        int fromIndex = vertexIndex(fromName);
        if (!vertexMatches(fromIndex, fromName)) {
            throw new GraphException("edge '" + fromName + "' -> '" + toName + "' not found.");
        }
        Vertex vertex = vertices.get(fromIndex);
        int index = edgeIndex(vertex, toName);
        if (!edgeMatches(vertex, index, toName)) {
            throw new GraphException("edge '" + fromName + "' -> '" + toName + "' not found.");
        }
        vertex.edges.remove(index);
        if (!DIRECTED.equals(variant)) {
            int toIndex = vertexIndex(toName);
            Vertex back = vertices.get(toIndex);
            int backIndex = edgeIndex(back, fromName);
            if (edgeMatches(back, backIndex, fromName)) {
                back.edges.remove(backIndex);
            }
        }
        edgeCount--;
        removes++;
    }

    /** Removes every vertex and edge; counters and peaks are kept. */
    public void clear() {
        vertices.clear();
        edgeCount = 0;
    }

    // -- queries -------------------------------------------------------------

    /** Whether the edge {@code from -> to} exists (missing vertices are false). */
    public boolean hasEdge(String fromName, String toName) {
        lookups++;
        int fromIndex = vertexIndex(fromName);
        if (!vertexMatches(fromIndex, fromName)) {
            return false;
        }
        Vertex vertex = vertices.get(fromIndex);
        return edgeMatches(vertex, edgeIndex(vertex, toName), toName);
    }

    /** Outgoing edges of {@code name} in code-point order; missing vertex errors. */
    public List<Edge> neighbors(String name) {
        lookups++;
        return List.copyOf(vertices.get(requireVertex(name)).edges);
    }

    /** Out-degree (directed) or degree (undirected); missing vertex errors. */
    public int degree(String name) {
        lookups++;
        return vertices.get(requireVertex(name)).edges.size();
    }

    /** {@code vertices} command: vertex count, counted as a lookup. */
    public int queryVertices() {
        lookups++;
        return vertices.size();
    }

    /** {@code edges} command: edge count, counted as a lookup. */
    public int queryEdges() {
        lookups++;
        return edgeCount;
    }

    /** {@code empty} command: whether there are no vertices, counted as a lookup. */
    public boolean queryEmpty() {
        lookups++;
        return vertices.isEmpty();
    }

    /** One line per vertex in code-point order: {@code name: [n(w), ...]}. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (Vertex vertex : vertices) {
            StringBuilder line = new StringBuilder();
            line.append(vertex.name).append(": [");
            for (int index = 0; index < vertex.edges.size(); index++) {
                if (index > 0) {
                    line.append(", ");
                }
                Edge edge = vertex.edges.get(index);
                line.append(edge.neighbor()).append('(').append(edge.weight()).append(')');
            }
            line.append(']');
            lines.add(line.toString());
        }
        return lines;
    }

    // -- traversals ----------------------------------------------------------

    /** Breadth-first order from {@code start}, neighbours visited in name order. */
    public List<String> bfs(String start) {
        traversals++;
        int startIndex = requireVertex(start);
        int count = vertices.size();
        boolean[] visited = new boolean[count];
        visited[startIndex] = true;
        List<Integer> queue = new ArrayList<>();
        queue.add(startIndex);
        int head = 0;
        List<String> order = new ArrayList<>();
        while (head < queue.size()) {
            int current = queue.get(head);
            head++;
            order.add(vertices.get(current).name);
            for (Edge edge : vertices.get(current).edges) {
                int neighborIndex = vertexIndex(edge.neighbor());
                if (!visited[neighborIndex]) {
                    visited[neighborIndex] = true;
                    queue.add(neighborIndex);
                }
            }
        }
        return order;
    }

    /**
     * Iterative depth-first pre-order from {@code start} with an explicit
     * stack. Neighbours are pushed in reverse code-point order (marking each
     * one visited when it is pushed), so the smallest neighbour is popped and
     * visited first. No recursion, so deep graphs cannot overflow the stack.
     */
    public List<String> dfs(String start) {
        traversals++;
        int startIndex = requireVertex(start);
        int count = vertices.size();
        boolean[] visited = new boolean[count];
        visited[startIndex] = true;
        List<Integer> stack = new ArrayList<>();
        stack.add(startIndex);
        List<String> order = new ArrayList<>();
        while (!stack.isEmpty()) {
            int current = stack.remove(stack.size() - 1);
            order.add(vertices.get(current).name);
            List<Edge> edges = vertices.get(current).edges;
            for (int position = edges.size() - 1; position >= 0; position--) {
                int neighborIndex = vertexIndex(edges.get(position).neighbor());
                if (!visited[neighborIndex]) {
                    visited[neighborIndex] = true;
                    stack.add(neighborIndex);
                }
            }
        }
        return order;
    }

    /** Whether {@code toName} is reachable from {@code fromName}. */
    public boolean connected(String fromName, String toName) {
        traversals++;
        int start = requireVertex(fromName);
        int target = requireVertex(toName);
        if (start == target) {
            return true;
        }
        int count = vertices.size();
        boolean[] visited = new boolean[count];
        visited[start] = true;
        List<Integer> stack = new ArrayList<>();
        stack.add(start);
        while (!stack.isEmpty()) {
            int current = stack.remove(stack.size() - 1);
            for (Edge edge : vertices.get(current).edges) {
                int neighborIndex = vertexIndex(edge.neighbor());
                if (neighborIndex == target) {
                    return true;
                }
                if (!visited[neighborIndex]) {
                    visited[neighborIndex] = true;
                    stack.add(neighborIndex);
                }
            }
        }
        return false;
    }

    /**
     * Connected components (directed: weakly connected), each sorted; ordered
     * by their smallest vertex name.
     */
    public List<List<String>> components() {
        traversals++;
        int count = vertices.size();
        boolean[] visited = new boolean[count];
        List<List<String>> result = new ArrayList<>();
        for (int seed = 0; seed < count; seed++) {
            if (visited[seed]) {
                continue;
            }
            visited[seed] = true;
            List<Integer> queue = new ArrayList<>();
            queue.add(seed);
            int head = 0;
            List<String> members = new ArrayList<>();
            while (head < queue.size()) {
                int current = queue.get(head);
                head++;
                String currentName = vertices.get(current).name;
                members.add(currentName);
                for (Edge edge : vertices.get(current).edges) {
                    int neighborIndex = vertexIndex(edge.neighbor());
                    if (!visited[neighborIndex]) {
                        visited[neighborIndex] = true;
                        queue.add(neighborIndex);
                    }
                }
                if (DIRECTED.equals(variant)) {
                    // Weak connectivity: also walk incoming arcs backwards.
                    for (int other = 0; other < count; other++) {
                        if (visited[other]) {
                            continue;
                        }
                        Vertex candidate = vertices.get(other);
                        if (edgeMatches(candidate, edgeIndex(candidate, currentName), currentName)) {
                            visited[other] = true;
                            queue.add(other);
                        }
                    }
                }
            }
            members.sort(KeyOrder::compare);
            result.add(members);
        }
        return result;
    }

    // -- Dijkstra ------------------------------------------------------------

    private record DijkstraResult(boolean[] known, long[] dist, int[] prev) {
    }

    private DijkstraResult dijkstra(int startIndex) {
        int count = vertices.size();
        boolean[] known = new boolean[count];
        long[] dist = new long[count];
        int[] prev = new int[count];
        for (int index = 0; index < count; index++) {
            prev[index] = -1;
        }
        boolean[] settled = new boolean[count];
        MinHeap heap = new MinHeap();
        known[startIndex] = true;
        heap.push(0L, startIndex);
        heapPushes++;
        while (!heap.isEmpty()) {
            MinHeap.Entry entry = heap.pop();
            heapPops++;
            int current = entry.vertex();
            long currentDistance = entry.distance();
            if (settled[current]) {
                continue;
            }
            settled[current] = true;
            String currentName = vertices.get(current).name;
            for (Edge edge : vertices.get(current).edges) {
                relaxations++;
                if (currentDistance > MAX_WEIGHT - edge.weight()) {
                    throw new GraphException("distance overflow on edge '"
                            + currentName + "' -> '" + edge.neighbor() + "'.");
                }
                long candidate = currentDistance + edge.weight();
                int neighborIndex = vertexIndex(edge.neighbor());
                if (!known[neighborIndex] || candidate < dist[neighborIndex]) {
                    known[neighborIndex] = true;
                    dist[neighborIndex] = candidate;
                    prev[neighborIndex] = current;
                    heap.push(candidate, neighborIndex);
                    heapPushes++;
                }
            }
        }
        return new DijkstraResult(known, dist, prev);
    }

    /** Shortest distances from {@code start} to every vertex. */
    public List<Distance> distances(String start) {
        dijkstraRuns++;
        int startIndex = requireVertex(start);
        DijkstraResult result = dijkstra(startIndex);
        List<Distance> distances = new ArrayList<>();
        for (int index = 0; index < vertices.size(); index++) {
            distances.add(new Distance(vertices.get(index).name, result.dist()[index],
                    result.known()[index]));
        }
        return distances;
    }

    /** One shortest path from {@code start} to {@code end} and its total weight. */
    public Path shortestPath(String start, String end) {
        dijkstraRuns++;
        int startIndex = requireVertex(start);
        int endIndex = requireVertex(end);
        DijkstraResult result = dijkstra(startIndex);
        if (!result.known()[endIndex]) {
            throw new GraphException("no path from '" + start + "' to '" + end + "'.");
        }
        List<String> path = new ArrayList<>();
        path.add(vertices.get(endIndex).name);
        int current = endIndex;
        while (current != startIndex) {
            current = result.prev()[current];
            path.add(vertices.get(current).name);
        }
        java.util.Collections.reverse(path);
        return new Path(path, result.dist()[endIndex]);
    }
}
