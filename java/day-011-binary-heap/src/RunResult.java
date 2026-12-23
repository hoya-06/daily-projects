import java.util.List;

/**
 * Day 11 — everything a finished run reports.
 *
 * @param variant        {@code min} or {@code max}
 * @param size           final entry count
 * @param peakSize       largest entry count reached during the run
 * @param capacity       final backing-array slot count
 * @param operations     number of commands executed
 * @param pushes         number of push commands executed
 * @param pops           number of pop commands executed
 * @param deletes        number of successful delete commands
 * @param builds         number of build commands executed
 * @param sorts          number of sort commands executed
 * @param comparisons    total key comparisons
 * @param swaps          total array-slot swaps
 * @param siftUps        number of sift-up routines run
 * @param siftDowns      number of sift-down routines run
 * @param reallocations  number of backing-array growths
 * @param entries        final entries in array order
 * @param output         lines printed by output-producing commands, each ending in LF
 */
public record RunResult(String variant, int size, int peakSize, int capacity, int operations,
        int pushes, int pops, int deletes, int builds, int sorts, long comparisons, long swaps,
        long siftUps, long siftDowns, long reallocations, List<KeyValue> entries, String output) {
}
