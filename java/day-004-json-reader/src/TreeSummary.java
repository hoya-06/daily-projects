/**
 * Day 4 — deterministic summary of a JSON tree.
 *
 * <p>The summary reports the root's kind, the total number of value nodes, the
 * count of each of the six kinds, the depth of the deepest node (root at depth
 * 1), the longest string value in decoded code points with a preview (first in
 * document order on a tie, cut to 32 code points plus an ellipsis), and the
 * smallest and largest number by exact mathematical value, reported as the
 * literal text of the first occurrence on a tie.
 *
 * <p>Object member names are not counted as string nodes and take no part in
 * the longest-string choice; every value is visited in document order.
 */
public final class TreeSummary {

    /** Code points shown in a longest-string preview before the ellipsis. */
    public static final int PREVIEW_LIMIT = 32;

    /** Appended to a preview that was cut. */
    public static final String ELLIPSIS = "…";

    /** Everything the summary report prints. */
    public record Summary(
            String source,
            String rootKind,
            int depth,
            int nodes,
            int[] counts,
            Integer longestLength,
            String longestPreview,
            String minNumber,
            String maxNumber) {
    }

    private TreeSummary() {
        // utility class
    }

    private static int kindIndex(String kind) {
        return switch (kind) {
            case "object" -> 0;
            case "array" -> 1;
            case "string" -> 2;
            case "number" -> 3;
            case "boolean" -> 4;
            default -> 5;
        };
    }

    /** Computes the summary of {@code root}, naming the input {@code source}. */
    public static Summary compute(JsonNode root, String source) {
        Walker walker = new Walker();
        walker.visit(root, 1);

        Integer longestLength = null;
        String longestPreview = null;
        if (walker.longestText != null) {
            longestLength = walker.longestLength;
            String preview = walker.longestText;
            if (longestLength > PREVIEW_LIMIT) {
                int end = preview.offsetByCodePoints(0, PREVIEW_LIMIT);
                preview = preview.substring(0, end) + ELLIPSIS;
            }
            longestPreview = preview;
        }

        int nodes = 0;
        for (int count : walker.counts) {
            nodes += count;
        }
        return new Summary(source, root.kind(), walker.deepest, nodes, walker.counts.clone(),
                longestLength, longestPreview, walker.minNumber, walker.maxNumber);
    }

    private static final class Walker {
        private final int[] counts = new int[6];
        private int deepest;
        private int longestLength = -1;
        private String longestText;
        private String minNumber;
        private String maxNumber;

        void visit(JsonNode node, int depth) {
            counts[kindIndex(node.kind())]++;
            if (depth > deepest) {
                deepest = depth;
            }

            if (node instanceof JsonNode.StringNode stringNode) {
                String value = stringNode.value();
                int size = value.codePointCount(0, value.length());
                if (size > longestLength) {
                    longestLength = size;
                    longestText = value;
                }
            } else if (node instanceof JsonNode.NumberNode numberNode) {
                String literal = numberNode.literal();
                if (minNumber == null || Numbers.compareNumbers(literal, minNumber) < 0) {
                    minNumber = literal;
                }
                if (maxNumber == null || Numbers.compareNumbers(literal, maxNumber) > 0) {
                    maxNumber = literal;
                }
            } else if (node instanceof JsonNode.ObjectNode object) {
                for (JsonNode.Member member : object.members()) {
                    visit(member.value(), depth + 1);
                }
            } else if (node instanceof JsonNode.ArrayNode array) {
                for (JsonNode element : array.elements()) {
                    visit(element, depth + 1);
                }
            }
        }
    }
}
