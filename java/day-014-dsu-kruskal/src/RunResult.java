/**
 * Day 14 — everything a finished run reports.
 *
 * @param vertices          final vertex count
 * @param peakVertices      largest vertex count reached during the run
 * @param edges             final recorded edge count
 * @param componentCount    final number of disjoint sets
 * @param operations        number of commands executed
 * @param adds              successful add commands
 * @param unions            union commands that merged two sets
 * @param noops             union commands where both vertices were already in one set
 * @param finds             calls to the interactive DSU's find routine
 * @param findSteps         parent links followed on the way up to a root
 * @param pathCompressions  parent links re-pointed straight onto a root
 * @param mstRuns           mst commands executed
 * @param sorts             hand-written merge sorts performed (one per mst)
 * @param comparisons       edge-key comparisons made by those sorts
 * @param edgesExamined     edges examined across mst runs
 * @param edgesAccepted     edges accepted across mst runs
 * @param lastMstWeight     total weight of the last mst run, or null before one
 * @param output            lines printed by output-producing commands, each ending in LF
 */
public record RunResult(int vertices, int peakVertices, int edges, int componentCount,
        long operations, long adds, long unions, long noops, long finds, long findSteps,
        long pathCompressions, long mstRuns, long sorts, long comparisons,
        long edgesExamined, long edgesAccepted, Long lastMstWeight, String output) {
}
