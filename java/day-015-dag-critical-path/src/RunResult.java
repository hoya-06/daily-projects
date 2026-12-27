import java.util.List;

/**
 * Day 15 — everything a finished run reports.
 *
 * @param vertices          final vertex count
 * @param peakVertices      largest vertex count reached during the run
 * @param edges             final edge count (parallel edges counted)
 * @param peakEdges         largest edge count reached during the run
 * @param operations        number of commands executed
 * @param adds              successful addVertex and addEdge commands
 * @param topoRuns          toposort commands executed
 * @param scheduleRuns      schedule commands executed
 * @param criticalRuns      criticalPath commands executed
 * @param heapPushes        entries pushed into the binary min-heap
 * @param heapPops          entries popped from the binary min-heap
 * @param comparisons       comparisons made by the binary min-heap
 * @param edgesExamined     adjacency entries examined by the algorithm phases
 * @param lastDuration      total project duration of the last schedule or
 *                          criticalPath run, or null before one
 * @param lastOrder         topological order of the last toposort, schedule
 *                          or criticalPath run, or null before one
 * @param lastCriticalPath  critical path of the last criticalPath run, or
 *                          null before one
 * @param output            lines printed by output-producing commands, each
 *                          ending in LF
 */
public record RunResult(int vertices, int peakVertices, int edges, int peakEdges,
        long operations, long adds, long topoRuns, long scheduleRuns, long criticalRuns,
        long heapPushes, long heapPops, long comparisons, long edgesExamined,
        Long lastDuration, List<String> lastOrder, List<String> lastCriticalPath,
        String output) {
}
