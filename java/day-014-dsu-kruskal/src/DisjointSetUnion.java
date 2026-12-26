import java.util.ArrayList;
import java.util.List;

/**
 * Day 14 — disjoint set union (union-find) and Kruskal's minimum spanning
 * tree, built from scratch on two integer arrays.
 *
 * <p>The arrays are indexed by <strong>vertex index</strong> — the position
 * of a vertex in the vertex list, which grows in insertion order (vertex 0 is
 * the first vertex added):
 *
 * <ul>
 *   <li>{@code parent[i]} — the parent of vertex i; a root is its own parent</li>
 *   <li>{@code size[i]} — the number of vertices in the set rooted at i
 *       (meaningful at roots)</li>
 * </ul>
 *
 * <p>There is no hash map, no library sort and no library graph. Vertex names
 * are compared in Unicode code-point order by {@link KeyOrder}, so the same
 * script produces the same forest and the same counters in all three
 * languages.
 *
 * <ul>
 *   <li><strong>Find</strong> is iterative and compresses every visited node
 *       straight onto the root. {@code finds} counts every call,
 *       {@code findSteps} counts the parent hops walked up to the root and
 *       {@code pathCompressions} counts the parent links actually re-pointed.</li>
 *   <li><strong>Union</strong> is <strong>union by size</strong>: the smaller
 *       set's root becomes a child of the larger set's root; on equal sizes
 *       the root with the smaller vertex index stays root. A union inside one
 *       set is counted in {@code noops} instead of {@code unions}.</li>
 *   <li><strong>Edges</strong> are kept in insertion order with their
 *       endpoints normalised to code-point order ({@code names[u] < names[v]})
 *       so an edge always prints as {@code u-v(w)}. Parallel edges are kept;
 *       self-loops are rejected.</li>
 *   <li><strong>Kruskal</strong> ({@link #mst()}) copies the recorded edges,
 *       sorts them with a hand-written stable bottom-up iterative merge sort
 *       keyed by {@code (weight, min(u, v), max(u, v))}, and runs Kruskal's
 *       rule on a <strong>fresh</strong> DSU over the current vertices. The
 *       interactive DSU is untouched and its find counters do not move. Every
 *       edge is examined; accepted weights are added with checked 64-bit
 *       addition (overflow is a runtime error).</li>
 *   <li><strong>Dump</strong> is a read-only view of the arrays in vertex
 *       index order; it neither compresses nor counts.</li>
 * </ul>
 */
public final class DisjointSetUnion {

    /** Largest weight, and largest MST total weight: 2^63 - 1. */
    public static final long MAX_WEIGHT = 9223372036854775807L;

    /**
     * One recorded undirected edge: two vertex indices and a weight.
     * {@code u} and {@code v} satisfy {@code names[u] < names[v]} in code-point
     * order, so the edge always prints as {@code name(u)-name(v)(weight)}.
     */
    public record Edge(int u, int v, long weight) {
    }

    private final List<String> names = new ArrayList<>();
    private final List<Integer> parent = new ArrayList<>();
    private final List<Integer> sizes = new ArrayList<>();
    private final List<Edge> edges = new ArrayList<>();
    private int componentCount;

    private long adds;
    private long unions;
    private long noops;
    private long finds;
    private long findSteps;
    private long pathCompressions;
    private long mstRuns;
    private long sorts;
    private long comparisons;
    private long edgesExamined;
    private long edgesAccepted;
    private Long lastMstWeight;

    // -- size ---------------------------------------------------------------

    /** Number of vertices currently present. */
    public int vertexCount() {
        return names.size();
    }

    /** Number of recorded edges. */
    public int edgeCount() {
        return edges.size();
    }

    /** Number of disjoint sets (components) among the vertices. */
    public int componentCount() {
        return componentCount;
    }

    // -- counters -----------------------------------------------------------

    public long adds() {
        return adds;
    }

    public long unions() {
        return unions;
    }

    public long noops() {
        return noops;
    }

    public long finds() {
        return finds;
    }

    public long findSteps() {
        return findSteps;
    }

    public long pathCompressions() {
        return pathCompressions;
    }

    public long mstRuns() {
        return mstRuns;
    }

    public long sorts() {
        return sorts;
    }

    public long comparisons() {
        return comparisons;
    }

    public long edgesExamined() {
        return edgesExamined;
    }

    public long edgesAccepted() {
        return edgesAccepted;
    }

    /** Total weight of the last mst run, or null before one (and after clear). */
    public Long lastMstWeight() {
        return lastMstWeight;
    }

    // -- inspection used by tests -------------------------------------------

    /** Name of vertex {@code index}. */
    public String nameAt(int index) {
        return names.get(index);
    }

    /** Parent index stored for vertex {@code index}. */
    public int parentAt(int index) {
        return parent.get(index);
    }

    /** Size stored for vertex {@code index} (meaningful at roots). */
    public int sizeAt(int index) {
        return sizes.get(index);
    }

    /** Recorded edge at insertion position {@code index}. */
    public Edge edgeAt(int index) {
        return edges.get(index);
    }

    // -- vertex lookup ------------------------------------------------------

    private int lookup(String name) {
        for (int index = 0; index < names.size(); index++) {
            if (names.get(index).equals(name)) {
                return index;
            }
        }
        return -1;
    }

    private int require(String name) {
        int index = lookup(name);
        if (index < 0) {
            throw new DsuException("vertex '" + name + "' does not exist.");
        }
        return index;
    }

    // -- operations ---------------------------------------------------------

    /** Adds {@code name} as a singleton set; a duplicate is an error. */
    public void add(String name) {
        if (lookup(name) >= 0) {
            throw new DsuException("vertex '" + name + "' already exists.");
        }
        names.add(name);
        parent.add(parent.size());
        sizes.add(1);
        adds++;
        componentCount++;
    }

    /** Iterative find with full path compression; counted. Returns the root index. */
    private int find(int vertex) {
        finds++;
        int root = vertex;
        int steps = 0;
        while (parent.get(root) != root) {
            root = parent.get(root);
            steps++;
        }
        findSteps += steps;
        int node = vertex;
        while (parent.get(node) != root) {
            int following = parent.get(node);
            parent.set(node, root);
            pathCompressions++;
            node = following;
        }
        return root;
    }

    /** Joins two roots by size (smaller index wins a tie); returns the new root. */
    private int unionRoots(int left, int right) {
        int keep;
        int lose;
        if (sizes.get(left) < sizes.get(right)
                || (sizes.get(left).equals(sizes.get(right)) && right < left)) {
            keep = right;
            lose = left;
        } else {
            keep = left;
            lose = right;
        }
        parent.set(lose, keep);
        sizes.set(keep, sizes.get(keep) + sizes.get(lose));
        return keep;
    }

    /** Merges the sets of {@code first} and {@code second}. */
    public void union(String first, String second) {
        int left = require(first);
        int right = require(second);
        int leftRoot = find(left);
        int rightRoot = find(right);
        if (leftRoot == rightRoot) {
            noops++;
            return;
        }
        unionRoots(leftRoot, rightRoot);
        unions++;
        componentCount--;
    }

    /** Canonical representative (root) name of {@code name}'s set. */
    public String find(String name) {
        return names.get(find(require(name)));
    }

    /** Whether {@code first} and {@code second} are in the same set. */
    public boolean same(String first, String second) {
        int left = require(first);
        int right = require(second);
        return find(left) == find(right);
    }

    /** Number of vertices in {@code name}'s set. */
    public int sizeOf(String name) {
        int root = find(require(name));
        return sizes.get(root);
    }

    /**
     * Every component as names in code-point order, ordered by its smallest
     * name. Calls the counted find once per vertex in vertex-index order, so
     * the path compression it does shows up in the find counters.
     */
    public List<List<String>> components() {
        List<Integer> groupRoots = new ArrayList<>();
        List<List<String>> groups = new ArrayList<>();
        for (int vertex = 0; vertex < names.size(); vertex++) {
            int root = find(vertex);
            int position = -1;
            for (int slot = 0; slot < groupRoots.size(); slot++) {
                if (groupRoots.get(slot) == root) {
                    position = slot;
                    break;
                }
            }
            if (position < 0) {
                groupRoots.add(root);
                List<String> group = new ArrayList<>();
                group.add(names.get(vertex));
                groups.add(group);
            } else {
                groups.get(position).add(names.get(vertex));
            }
        }
        for (List<String> members : groups) {
            insertionSortNames(members);
        }
        insertionSortGroups(groups);
        return groups;
    }

    /** Records an undirected weighted edge; self-loops are an error. */
    public void addEdge(String first, String second, long weight) {
        int left = require(first);
        int right = require(second);
        if (left == right) {
            throw new DsuException("self-loop on '" + first + "' is not allowed.");
        }
        if (KeyOrder.compare(names.get(right), names.get(left)) < 0) {
            int swap = left;
            left = right;
            right = swap;
        }
        edges.add(new Edge(left, right, weight));
    }

    /**
     * Runs Kruskal over the recorded edges and returns the report line, e.g.
     * {@code [a-b(1), b-c(2)] = 3}, with
     * {@code  (disconnected: K components)} appended when the forest does not
     * span every vertex. The recorded edges are copied and sorted; a fresh
     * DSU accepts each edge that joins two sets. Overflow of the total weight
     * past {@link #MAX_WEIGHT} throws {@link DsuException}.
     */
    public String mst() {
        mstRuns++;
        sorts++;
        List<Edge> ordered = mergeSort(edges);

        int count = names.size();
        int[] freshParent = new int[count];
        int[] freshSize = new int[count];
        for (int index = 0; index < count; index++) {
            freshParent[index] = index;
            freshSize[index] = 1;
        }

        long total = 0;
        List<Edge> accepted = new ArrayList<>();
        for (Edge edge : ordered) {
            edgesExamined++;
            int leftRoot = freshFind(freshParent, edge.u());
            int rightRoot = freshFind(freshParent, edge.v());
            if (leftRoot == rightRoot) {
                continue;
            }
            if (total > MAX_WEIGHT - edge.weight()) {
                throw new DsuException("total weight overflow on edge '"
                        + names.get(edge.u()) + "-" + names.get(edge.v()) + "'.");
            }
            int keep;
            int lose;
            if (freshSize[leftRoot] < freshSize[rightRoot]
                    || (freshSize[leftRoot] == freshSize[rightRoot] && rightRoot < leftRoot)) {
                keep = rightRoot;
                lose = leftRoot;
            } else {
                keep = leftRoot;
                lose = rightRoot;
            }
            freshParent[lose] = keep;
            freshSize[keep] += freshSize[lose];
            accepted.add(edge);
            edgesAccepted++;
            total += edge.weight();
        }

        lastMstWeight = total;
        StringBuilder line = new StringBuilder("[");
        for (int index = 0; index < accepted.size(); index++) {
            if (index > 0) {
                line.append(", ");
            }
            Edge edge = accepted.get(index);
            line.append(names.get(edge.u())).append('-').append(names.get(edge.v()))
                    .append('(').append(edge.weight()).append(')');
        }
        line.append("] = ").append(total);
        if (count >= 2 && accepted.size() < count - 1) {
            line.append(" (disconnected: ").append(count - accepted.size())
                    .append(" components)");
        }
        return line.toString();
    }

    private static int freshFind(int[] freshParent, int vertex) {
        int root = vertex;
        while (freshParent[root] != root) {
            root = freshParent[root];
        }
        int node = vertex;
        while (freshParent[node] != root) {
            int following = freshParent[node];
            freshParent[node] = root;
            node = following;
        }
        return root;
    }

    /** Read-only view of the arrays in vertex-index order (no counting). */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        for (int vertex = 0; vertex < names.size(); vertex++) {
            int root = vertex;
            while (parent.get(root) != root) {
                root = parent.get(root);
            }
            lines.add(names.get(vertex) + ": parent=" + names.get(parent.get(vertex))
                    + ", size=" + sizes.get(root) + ", root=" + names.get(root));
        }
        return lines;
    }

    /** Drops vertices, edges, DSU state and lastMstWeight; cumulative counters stay. */
    public void clear() {
        names.clear();
        parent.clear();
        sizes.clear();
        edges.clear();
        componentCount = 0;
        lastMstWeight = null;
    }

    // -- hand-written sort --------------------------------------------------

    /** Whether edge {@code left} has a smaller Kruskal key than {@code right}. */
    private boolean edgeBefore(Edge left, Edge right) {
        if (left.weight() != right.weight()) {
            return left.weight() < right.weight();
        }
        int byFirst = KeyOrder.compare(names.get(left.u()), names.get(right.u()));
        if (byFirst != 0) {
            return byFirst < 0;
        }
        return KeyOrder.compare(names.get(left.v()), names.get(right.v())) < 0;
    }

    /**
     * Stable bottom-up iterative merge sort of edge records. One
     * {@code comparison} is counted for every edge-key comparison performed
     * while merging; the test that ends a merge when one run is exhausted is
     * not a key comparison. The right run is taken only when it is strictly
     * smaller, so equal keys keep their insertion order.
     */
    private List<Edge> mergeSort(List<Edge> input) {
        int count = input.size();
        List<Edge> source = new ArrayList<>(input);
        List<Edge> target = new ArrayList<>(count);
        for (int index = 0; index < count; index++) {
            target.add(null);
        }
        int width = 1;
        while (width < count) {
            int start = 0;
            while (start < count) {
                int middle = Math.min(start + width, count);
                int high = Math.min(start + 2 * width, count);
                if (middle >= high) {
                    for (int index = start; index < high; index++) {
                        target.set(index, source.get(index));
                    }
                } else {
                    int left = start;
                    int right = middle;
                    int out = start;
                    while (left < middle && right < high) {
                        comparisons++;
                        if (edgeBefore(source.get(right), source.get(left))) {
                            target.set(out, source.get(right));
                            right++;
                        } else {
                            target.set(out, source.get(left));
                            left++;
                        }
                        out++;
                    }
                    while (left < middle) {
                        target.set(out, source.get(left));
                        left++;
                        out++;
                    }
                    while (right < high) {
                        target.set(out, source.get(right));
                        right++;
                        out++;
                    }
                }
                start += 2 * width;
            }
            List<Edge> swap = source;
            source = target;
            target = swap;
            width *= 2;
        }
        return source;
    }

    private static void insertionSortNames(List<String> names) {
        for (int index = 1; index < names.size(); index++) {
            String value = names.get(index);
            int position = index - 1;
            while (position >= 0 && KeyOrder.compare(names.get(position), value) > 0) {
                names.set(position + 1, names.get(position));
                position--;
            }
            names.set(position + 1, value);
        }
    }

    private static void insertionSortGroups(List<List<String>> groups) {
        for (int index = 1; index < groups.size(); index++) {
            List<String> value = groups.get(index);
            int position = index - 1;
            while (position >= 0
                    && KeyOrder.compare(groups.get(position).get(0), value.get(0)) > 0) {
                groups.set(position + 1, groups.get(position));
                position--;
            }
            groups.set(position + 1, value);
        }
    }
}
