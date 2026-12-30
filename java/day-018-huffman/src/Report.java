/**
 * Day 18 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with {@code lastCodeLength}, which shows {@code -} until an encode has
 * completed (and after {@code clear}). The JSON report is pretty-printed with
 * the same fields; the absent length is {@code null}. Non-ASCII text stays
 * readable in JSON quoting.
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

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("operations", Long.toString(result.operations())));
        out.append(row("builds", Long.toString(result.builds())));
        out.append(row("heapPushes", Long.toString(result.heapPushes())));
        out.append(row("heapPops", Long.toString(result.heapPops())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("merges", Long.toString(result.merges())));
        out.append(row("encodes", Long.toString(result.encodes())));
        out.append(row("decodes", Long.toString(result.decodes())));
        out.append(row("encodedBits", Long.toString(result.encodedBits())));
        out.append(row("decodedChars", Long.toString(result.decodedChars())));
        out.append(row("symbolCount", Long.toString(result.symbolCount())));
        out.append(row("treeNodes", Long.toString(result.treeNodes())));
        out.append(row("lastCodeLength", result.lastCodeLength() == null
                ? "-" : Long.toString(result.lastCodeLength())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"builds\": ").append(result.builds()).append(",\n");
        out.append("  \"heapPushes\": ").append(result.heapPushes()).append(",\n");
        out.append("  \"heapPops\": ").append(result.heapPops()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"merges\": ").append(result.merges()).append(",\n");
        out.append("  \"encodes\": ").append(result.encodes()).append(",\n");
        out.append("  \"decodes\": ").append(result.decodes()).append(",\n");
        out.append("  \"encodedBits\": ").append(result.encodedBits()).append(",\n");
        out.append("  \"decodedChars\": ").append(result.decodedChars()).append(",\n");
        out.append("  \"symbolCount\": ").append(result.symbolCount()).append(",\n");
        out.append("  \"treeNodes\": ").append(result.treeNodes()).append(",\n");
        out.append("  \"lastCodeLength\": ")
                .append(result.lastCodeLength() == null
                        ? "null" : Long.toString(result.lastCodeLength()))
                .append('\n');
        out.append("}\n");
        return out.toString();
    }
}
