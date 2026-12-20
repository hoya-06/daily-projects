import java.util.List;

/**
 * Day 8 — everything a finished run reports.
 *
 * @param backend       backend name ({@code array} or {@code list})
 * @param capacity      current array capacity, or {@code null} for the linked backend
 * @param limit         capacity limit, or {@code null} when unbounded
 * @param size          final number of elements
 * @param peakSize      largest size reached during the run
 * @param operations    number of commands executed
 * @param pushes        number of successful push commands
 * @param pops          number of successful pop commands
 * @param reallocations number of array growth reallocations
 * @param nodes         live node count, or {@code null} for the array backend
 * @param contents      final contents from front to back
 * @param output        lines printed by output-producing commands, each ending in LF
 */
public record RunResult(String backend, Integer capacity, Integer limit, int size,
        int peakSize, int operations, int pushes, int pops, int reallocations,
        Integer nodes, List<String> contents, String output) {
}
