import java.util.List;

/**
 * Day 10 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and
 * prints {@code -} for the slots that do not apply to the plain variant
 * ({@code rotations}, {@code ll}, {@code rr}, {@code lr}, {@code rl}). The
 * JSON report is pretty-printed; those slots are {@code null}, and
 * {@code keys} is a one-line array of quoted strings in ascending code-point
 * order. Only JSON's mandatory escapes are used so non-ASCII text stays
 * readable.
 */
public final class Report {

    /** Width of the key column in the stats report. */
    public static final int KEY_WIDTH = 20;

    private Report() {
        // utility class
    }

    /** Quotes {@code text} as a JSON string, keeping non-ASCII text readable. */
    public static String jsonQuote(String text) {
        StringBuilder out = new StringBuilder();
        out.append('"');
        for (int index = 0; index < text.length(); index++) {
            char c = text.charAt(index);
            switch (c) {
                case '"' -> out.append("\\\"");
                case '\\' -> out.append("\\\\");
                case '\n' -> out.append("\\n");
                case '\r' -> out.append("\\r");
                case '\t' -> out.append("\\t");
                case '\b' -> out.append("\\b");
                case '\f' -> out.append("\\f");
                default -> {
                    if (c < 0x20) {
                        out.append(String.format("\\u%04x", (int) c));
                    } else {
                        out.append(c);
                    }
                }
            }
        }
        out.append('"');
        return out.toString();
    }

    private static String padKey(String key) {
        int width = key.codePointCount(0, key.length());
        StringBuilder out = new StringBuilder(key);
        for (int i = width; i < KEY_WIDTH; i++) {
            out.append(' ');
        }
        return out.toString();
    }

    private static String row(String key, String value) {
        return padKey(key) + "  " + value + "\n";
    }

    private static String nullable(Integer value) {
        return value == null ? "-" : value.toString();
    }

    private static String nullableJson(Integer value) {
        return value == null ? "null" : value.toString();
    }

    private static String keysJson(List<String> keys) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < keys.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(jsonQuote(keys.get(index)));
        }
        return out.append(']').toString();
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("variant", result.variant()));
        out.append(row("nodes", Integer.toString(result.nodes())));
        out.append(row("peakNodes", Integer.toString(result.peakNodes())));
        out.append(row("height", Integer.toString(result.height())));
        out.append(row("leaves", Integer.toString(result.leaves())));
        out.append(row("operations", Integer.toString(result.operations())));
        out.append(row("inserts", Integer.toString(result.inserts())));
        out.append(row("overwrites", Integer.toString(result.overwrites())));
        out.append(row("deletes", Integer.toString(result.deletes())));
        out.append(row("deletesLeaf", Integer.toString(result.deletesLeaf())));
        out.append(row("deletesOneChild", Integer.toString(result.deletesOneChild())));
        out.append(row("deletesTwoChildren", Integer.toString(result.deletesTwoChildren())));
        out.append(row("lookups", Integer.toString(result.lookups())));
        out.append(row("comparisons", Integer.toString(result.comparisons())));
        out.append(row("rotations", nullable(result.rotations())));
        out.append(row("ll", nullable(result.ll())));
        out.append(row("rr", nullable(result.rr())));
        out.append(row("lr", nullable(result.lr())));
        out.append(row("rl", nullable(result.rl())));
        out.append(row("keys", Engine.formatKeys(result.keys())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"variant\": ").append(jsonQuote(result.variant())).append(",\n");
        out.append("  \"nodes\": ").append(result.nodes()).append(",\n");
        out.append("  \"peakNodes\": ").append(result.peakNodes()).append(",\n");
        out.append("  \"height\": ").append(result.height()).append(",\n");
        out.append("  \"leaves\": ").append(result.leaves()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"inserts\": ").append(result.inserts()).append(",\n");
        out.append("  \"overwrites\": ").append(result.overwrites()).append(",\n");
        out.append("  \"deletes\": ").append(result.deletes()).append(",\n");
        out.append("  \"deletesLeaf\": ").append(result.deletesLeaf()).append(",\n");
        out.append("  \"deletesOneChild\": ").append(result.deletesOneChild()).append(",\n");
        out.append("  \"deletesTwoChildren\": ").append(result.deletesTwoChildren()).append(",\n");
        out.append("  \"lookups\": ").append(result.lookups()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"rotations\": ").append(nullableJson(result.rotations())).append(",\n");
        out.append("  \"ll\": ").append(nullableJson(result.ll())).append(",\n");
        out.append("  \"rr\": ").append(nullableJson(result.rr())).append(",\n");
        out.append("  \"lr\": ").append(nullableJson(result.lr())).append(",\n");
        out.append("  \"rl\": ").append(nullableJson(result.rl())).append(",\n");
        out.append("  \"keys\": ").append(keysJson(result.keys())).append('\n');
        out.append("}\n");
        return out.toString();
    }
}
