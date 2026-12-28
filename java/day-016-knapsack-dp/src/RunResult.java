import java.util.List;

/**
 * Day 16 — everything a finished run reports.
 *
 * @param items        final item count
 * @param peakItems    largest item count reached during the run
 * @param operations   number of commands executed
 * @param adds         successful add commands
 * @param removes      successful remove commands
 * @param solves       completed solve and table runs
 * @param dpCells      total cells of every allocated table, base row included
 * @param transitions  total DP cells written in rows 1..n
 * @param comparisons  total take-vs-skip comparisons during the DP fill
 * @param lastCapacity capacity of the last completed solve or table, or null
 * @param lastValue    optimal value of the last completed solve or table, or null
 * @param lastWeight   used weight of the last completed solve or table, or null
 * @param lastChosen   chosen names of the last completed solve or table in
 *                     code-point order, or null
 * @param output       lines printed by output-producing commands, each ending
 *                     in LF
 */
public record RunResult(int items, int peakItems, long operations, long adds, long removes,
        long solves, long dpCells, long transitions, long comparisons, Long lastCapacity,
        Long lastValue, Long lastWeight, List<String> lastChosen, String output) {
}
