/**
 * Day 18 — everything a finished run reports.
 *
 * @param operations      successful executed operations
 * @param builds          successful builds
 * @param heapPushes      cumulative heap pushes during builds
 * @param heapPops        cumulative heap pops during builds
 * @param comparisons     cumulative heap entry comparisons during builds
 * @param merges          cumulative internal nodes created
 * @param encodes         successful encodes
 * @param decodes         successful decodes
 * @param encodedBits     cumulative bits produced by encodes
 * @param decodedChars    cumulative code points produced by decodes
 * @param symbolCount     current frequency-table size
 * @param treeNodes       nodes in the current tree, 0 when unbuilt
 * @param lastCodeLength  bit length of the last encode, or null
 * @param output          the operation output lines
 */
public record RunResult(long operations, long builds, long heapPushes, long heapPops,
        long comparisons, long merges, long encodes, long decodes, long encodedBits,
        long decodedChars, long symbolCount, long treeNodes, Long lastCodeLength,
        String output) {
}
