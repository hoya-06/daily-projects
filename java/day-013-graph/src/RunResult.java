import java.util.List;

/**
 * Day 13 — everything a finished run reports.
 *
 * @param variant       graph variant ({@code undirected} or {@code directed})
 * @param vertices      final vertex count
 * @param peakVertices  largest vertex count reached during the run
 * @param edges         final edge count (undirected edges or directed arcs)
 * @param peakEdges     largest edge count reached during the run
 * @param operations    number of commands executed
 * @param adds          successful addVertex and addEdge commands
 * @param removes       successful removeEdge commands
 * @param lookups       hasEdge/neighbors/degree/vertices/edges/empty commands
 * @param traversals    bfs/dfs/connected/components commands
 * @param dijkstraRuns  distances/shortestPath commands
 * @param relaxations   outgoing edges examined from settled vertices
 * @param heapPushes    entries pushed into the binary min-heap
 * @param heapPops      entries popped from the binary min-heap
 * @param vertexNames   every vertex name in Unicode code-point order
 * @param output        lines printed by output-producing commands, each ending in LF
 */
public record RunResult(String variant, int vertices, int peakVertices, int edges,
        int peakEdges, int operations, long adds, long removes, long lookups,
        long traversals, long dijkstraRuns, long relaxations, long heapPushes,
        long heapPops, List<String> vertexNames, String output) {
}
