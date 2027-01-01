/**
 * Day 20 — everything a finished run reports.
 *
 * @param operations       successful executed operations
 * @param solves           completed {@code solve} commands
 * @param counts           completed {@code count} commands
 * @param nodesVisited     cumulative candidate digits examined
 * @param placements       cumulative successful placements
 * @param backtracks       cumulative step-backs to the previous empty cell
 * @param constraintChecks cumulative boolean-table lookups
 * @param solutionsFound   cumulative complete solutions reached
 * @param givenCount       number of currently set givens
 * @param emptyCells       number of currently empty cells
 * @param lastSolution     compact 81-digit solution printed by the last
 *                         successful {@code solve}, or null
 * @param output           the operation output lines
 */
public record RunResult(long operations, long solves, long counts, long nodesVisited,
        long placements, long backtracks, long constraintChecks, long solutionsFound,
        int givenCount, int emptyCells, String lastSolution, String output) {
}
