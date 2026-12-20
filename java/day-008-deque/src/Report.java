import java.util.List;

/**
 * Day 8 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 14 columns followed by two spaces and
 * prints {@code -} for the slot a backend does not have ({@code nodes} for
 * the array backend, {@code capacity} for the linked-list backend). The JSON
 * report is pretty-printed; {@code capacity} and {@code nodes} are
 * {@code null} where inapplicable, {@code limit} is {@code null} when
 * unbounded, an empty {@code contents} array stays on one line, and only
 * JSON's mandatory escapes are used so non-ASCII text stays readable.
 */
public final class Report {

    /** Width of the key column in the stats report. */
    public static final int KEY_WIDTH = 14;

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
        String contents = "[" + String.join(", ", result.contents()) + "]";
        StringBuilder out = new StringBuilder();
        out.append(row("backend", result.backend()));
        out.append(row("capacity", result.capacity() == null ? "-" : result.capacity().toString()));
        out.append(row("limit", result.limit() == null ? "none" : result.limit().toString()));
        out.append(row("size", Integer.toString(result.size())));
        out.append(row("peakSize", Integer.toString(result.peakSize())));
        out.append(row("operations", Integer.toString(result.operations())));
        out.append(row("pushes", Integer.toString(result.pushes())));
        out.append(row("pops", Integer.toString(result.pops())));
        out.append(row("reallocations", Integer.toString(result.reallocations())));
        out.append(row("nodes", result.nodes() == null ? "-" : result.nodes().toString()));
        out.append(row("contents", contents));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"backend\": ").append(jsonQuote(result.backend())).append(",\n");
        out.append("  \"capacity\": ")
                .append(result.capacity() == null ? "null" : result.capacity().toString())
                .append(",\n");
        out.append("  \"limit\": ")
                .append(result.limit() == null ? "null" : result.limit().toString())
                .append(",\n");
        out.append("  \"size\": ").append(result.size()).append(",\n");
        out.append("  \"peakSize\": ").append(result.peakSize()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"pushes\": ").append(result.pushes()).append(",\n");
        out.append("  \"pops\": ").append(result.pops()).append(",\n");
        out.append("  \"reallocations\": ").append(result.reallocations()).append(",\n");
        out.append("  \"nodes\": ")
                .append(result.nodes() == null ? "null" : result.nodes().toString())
                .append(",\n");
        List<String> contents = result.contents();
        if (contents.isEmpty()) {
            out.append("  \"contents\": []\n");
        } else {
            out.append("  \"contents\": [\n");
            for (int index = 0; index < contents.size(); index++) {
                out.append("    ").append(jsonQuote(contents.get(index)));
                out.append(index + 1 < contents.size() ? "," : "");
                out.append('\n');
            }
            out.append("  ]\n");
        }
        out.append("}\n");
        return out.toString();
    }
}
