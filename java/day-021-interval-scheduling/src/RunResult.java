/**
 * Day 021 — everything a finished run reports.
 *
 * @param operations        successful executed operations
 * @param adds              successful {@code add} commands
 * @param removes           successful {@code remove} commands
 * @param sorts             merge sorts run by schedule / weighted / merge
 * @param comparisons       key comparisons made by those merge sorts
 * @param schedules         completed {@code schedule} commands
 * @param weighteds         completed {@code weighted} commands
 * @param merges            completed {@code merge} commands
 * @param intervalCount     number of intervals currently stored
 * @param peakIntervals     largest interval count seen after any operation
 * @param lastScheduleCount count of the last {@code schedule}, or null
 * @param lastWeightedValue optimal weight of the last {@code weighted}, or null
 * @param output            the operation output lines
 */
public record RunResult(long operations, long adds, long removes, long sorts,
        long comparisons, long schedules, long weighteds, long merges, int intervalCount,
        int peakIntervals, Long lastScheduleCount, Long lastWeightedValue, String output) {
}
