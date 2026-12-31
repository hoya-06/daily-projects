/**
 * Day 19 — everything a finished run reports.
 *
 * @param operations       successful executed operations
 * @param solves           completed {@code solve} commands
 * @param counts           completed {@code count} commands
 * @param lists            completed {@code list} commands
 * @param nodesVisited     cumulative candidate placements examined
 * @param placements       cumulative successful placements
 * @param backtracks       cumulative step-backs to the previous row
 * @param constraintChecks cumulative boolean-array lookups
 * @param solutionsFound   cumulative complete solutions reached
 * @param boardSize        current board size N
 * @param fixedQueens      number of currently fixed queens
 * @param lastSolution     last solution printed by {@code solve}, or null
 * @param output           the operation output lines
 */
public record RunResult(long operations, long solves, long counts, long lists,
        long nodesVisited, long placements, long backtracks, long constraintChecks,
        long solutionsFound, int boardSize, int fixedQueens, int[] lastSolution,
        String output) {
}
