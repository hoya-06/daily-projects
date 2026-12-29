/**
 * Day 17 — everything a finished run reports.
 *
 * @param operations    number of commands executed
 * @param runs          completed DP runs ({@code distance}/{@code align}/{@code ops}/{@code table})
 * @param dpCells       total cells of every allocated table
 * @param comparisons   total character equality tests in the fills ({@code m * n} per run)
 * @param matches       total keep steps over all completed runs
 * @param substitutions total replace steps over all completed runs
 * @param deletions     total delete steps over all completed runs
 * @param insertions    total insert steps over all completed runs
 * @param lastDistance  distance of the last completed run, or null
 * @param lenA          current length of A in code points
 * @param lenB          current length of B in code points
 * @param output        lines printed by output-producing commands, each ending in LF
 */
public record RunResult(long operations, long runs, long dpCells, long comparisons,
        long matches, long substitutions, long deletions, long insertions, Long lastDistance,
        int lenA, int lenB, String output) {
}
