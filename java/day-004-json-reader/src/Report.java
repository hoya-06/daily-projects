import java.util.Locale;

/**
 * Day 4 — the outputs: the summary report and the selected value.
 *
 * <p>Laid out by rules written down here rather than by a formatting library,
 * so the Python and C versions reproduce them byte for byte: summary labels
 * padded to 13 characters, the six kind counts indented two spaces and padded
 * to 11, fixed JSON key order, and one hand-written string escaper that keeps
 * non-ASCII text readable.
 */
public final class Report {

    /** Width of the summary labels. */
    public static final int LABEL_WIDTH = 13;

    /** Width of the kind labels under the counts. */
    public static final int KIND_LABEL_WIDTH = 11;

    private Report() {
        // utility class
    }

    /** Quotes {@code text} as a JSON string, keeping non-ASCII text readable. */
    public static String jsonQuote(String text) {
        StringBuilder out = new StringBuilder("\"");
        for (int index = 0; index < text.length(); index++) {
            char ch = text.charAt(index);
            switch (ch) {
                case '"' -> out.append("\\\"");
                case '\\' -> out.append("\\\\");
                case '\n' -> out.append("\\n");
                case '\r' -> out.append("\\r");
                case '\t' -> out.append("\\t");
                case '\b' -> out.append("\\b");
                case '\f' -> out.append("\\f");
                default -> {
                    if (ch < 0x20) {
                        out.append(String.format(Locale.ROOT, "\\u%04x", (int) ch));
                    } else {
                        out.append(ch);
                    }
                }
            }
        }
        out.append('"');
        return out.toString();
    }

    private static String padRight(String text, int width) {
        StringBuilder out = new StringBuilder(text);
        while (out.length() < width) {
            out.append(' ');
        }
        return out.toString();
    }

    /** Renders the human-readable summary, ending with a newline. */
    public static String renderSummaryText(TreeSummary.Summary summary) {
        StringBuilder out = new StringBuilder();
        out.append(padRight("input", LABEL_WIDTH)).append(' ').append(summary.source()).append('\n');
        out.append(padRight("root", LABEL_WIDTH)).append(' ').append(summary.rootKind()).append('\n');
        out.append(padRight("depth", LABEL_WIDTH)).append(' ').append(summary.depth()).append('\n');
        out.append(padRight("nodes", LABEL_WIDTH)).append(' ').append(summary.nodes()).append('\n');
        for (int index = 0; index < JsonNode.KINDS.length; index++) {
            out.append("  ").append(padRight(JsonNode.KINDS[index], KIND_LABEL_WIDTH))
                    .append(' ').append(summary.counts()[index]).append('\n');
        }
        if (summary.longestLength() == null) {
            out.append(padRight("longestString", LABEL_WIDTH)).append(" -\n");
        } else {
            out.append(padRight("longestString", LABEL_WIDTH)).append(' ')
                    .append(summary.longestLength()).append("  ")
                    .append(jsonQuote(summary.longestPreview())).append('\n');
        }
        out.append(padRight("minNumber", LABEL_WIDTH)).append(' ')
                .append(summary.minNumber() == null ? "-" : summary.minNumber()).append('\n');
        out.append(padRight("maxNumber", LABEL_WIDTH)).append(' ')
                .append(summary.maxNumber() == null ? "-" : summary.maxNumber()).append('\n');
        return out.toString();
    }

    /** Renders the same summary as JSON, ending with a newline. */
    public static String renderSummaryJson(TreeSummary.Summary summary) {
        StringBuilder counts = new StringBuilder();
        for (int index = 0; index < JsonNode.KINDS.length; index++) {
            if (index > 0) {
                counts.append(", ");
            }
            counts.append(jsonQuote(JsonNode.KINDS[index])).append(": ")
                    .append(summary.counts()[index]);
        }

        String longest;
        if (summary.longestLength() == null) {
            longest = "null";
        } else {
            longest = "{\"length\": " + summary.longestLength() + ", \"preview\": "
                    + jsonQuote(summary.longestPreview()) + "}";
        }
        String minNumber = summary.minNumber() == null ? "null" : jsonQuote(summary.minNumber());
        String maxNumber = summary.maxNumber() == null ? "null" : jsonQuote(summary.maxNumber());

        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"input\": ").append(jsonQuote(summary.source())).append(",\n");
        out.append("  \"root\": ").append(jsonQuote(summary.rootKind())).append(",\n");
        out.append("  \"depth\": ").append(summary.depth()).append(",\n");
        out.append("  \"nodes\": ").append(summary.nodes()).append(",\n");
        out.append("  \"counts\": {").append(counts).append("},\n");
        out.append("  \"longestString\": ").append(longest).append(",\n");
        out.append("  \"minNumber\": ").append(minNumber).append(",\n");
        out.append("  \"maxNumber\": ").append(maxNumber).append('\n');
        out.append("}\n");
        return out.toString();
    }

    /** Renders {@code node} as compact JSON, preserving number literals and key order. */
    public static String renderCompact(JsonNode node) {
        StringBuilder out = new StringBuilder();
        appendCompact(out, node);
        return out.toString();
    }

    private static void appendCompact(StringBuilder out, JsonNode node) {
        if (node instanceof JsonNode.ObjectNode object) {
            out.append('{');
            for (int index = 0; index < object.members().size(); index++) {
                if (index > 0) {
                    out.append(',');
                }
                JsonNode.Member member = object.members().get(index);
                out.append(jsonQuote(member.key())).append(':');
                appendCompact(out, member.value());
            }
            out.append('}');
        } else if (node instanceof JsonNode.ArrayNode array) {
            out.append('[');
            for (int index = 0; index < array.elements().size(); index++) {
                if (index > 0) {
                    out.append(',');
                }
                appendCompact(out, array.elements().get(index));
            }
            out.append(']');
        } else if (node instanceof JsonNode.StringNode stringNode) {
            out.append(jsonQuote(stringNode.value()));
        } else if (node instanceof JsonNode.NumberNode numberNode) {
            out.append(numberNode.literal());
        } else if (node instanceof JsonNode.BooleanNode booleanNode) {
            out.append(booleanNode.value() ? "true" : "false");
        } else if (node instanceof JsonNode.NullNode) {
            out.append("null");
        }
    }

    /**
     * Renders the value a {@code --path} query selected, ending with a newline.
     *
     * <p>With {@code asJson} the value is always compact JSON. Without it, a
     * string is printed as its decoded text, a number as its literal, a
     * boolean or null as its word, and a container as compact JSON.
     */
    public static String renderSelected(JsonNode node, boolean asJson) {
        if (asJson) {
            return renderCompact(node) + "\n";
        }
        if (node instanceof JsonNode.StringNode stringNode) {
            return stringNode.value() + "\n";
        }
        if (node instanceof JsonNode.NumberNode numberNode) {
            return numberNode.literal() + "\n";
        }
        if (node instanceof JsonNode.BooleanNode booleanNode) {
            return (booleanNode.value() ? "true" : "false") + "\n";
        }
        if (node instanceof JsonNode.NullNode) {
            return "null\n";
        }
        return renderCompact(node) + "\n";
    }
}
