import java.util.List;

/**
 * Day 12 — everything a finished run reports.
 *
 * @param size          final word count
 * @param peakSize      largest word count reached during the run
 * @param nodes         final live node count, including the root
 * @param peakNodes     largest live node count reached during the run
 * @param height        final maximum depth in edges
 * @param operations    number of commands executed
 * @param inserts       insertion attempts (insert commands and build words)
 * @param duplicates    attempts whose word was already stored
 * @param deletes       successful delete commands
 * @param prunedNodes   nodes removed by bottom-up pruning after deletes
 * @param lookups       contains/startsWith/count/keys/longestPrefix commands
 * @param builds        build commands executed
 * @param charsVisited  code points examined while walking down from the root
 * @param words         every stored word in Unicode code-point order
 * @param output        lines printed by output-producing commands, each ending in LF
 */
public record RunResult(int size, int peakSize, int nodes, int peakNodes, int height,
        int operations, long inserts, long duplicates, long deletes, long prunedNodes,
        long lookups, long builds, long charsVisited, List<String> words, String output) {
}
