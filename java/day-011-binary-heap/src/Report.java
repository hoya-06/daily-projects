import java.util.List;

/**
 * Day 11 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with an {@code entries} row in array order ({@code [k1=v1, k2=v2]}). The
 * JSON report is pretty-printed; {@code entries} is a one-line array of
 * {@code {"key": ..., "value": ...}} objects. Only JSON's mandatory escapes
 * are used so non-ASCII text stays readable.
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

    private static String entriesJson(List<KeyValue> entries) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < entries.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            KeyValue entry = entries.get(index);
            out.append("{\"key\": ").append(jsonQuote(entry.key()))
                    .append(", \"value\": ").append(jsonQuote(entry.value())).append('}');
        }
        return out.append(']').toString();
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("variant", result.variant()));
        out.append(row("size", Integer.toString(result.size())));
        out.append(row("peakSize", Integer.toString(result.peakSize())));
        out.append(row("capacity", Integer.toString(result.capacity())));
        out.append(row("operations", Integer.toString(result.operations())));
        out.append(row("pushes", Integer.toString(result.pushes())));
        out.append(row("pops", Integer.toString(result.pops())));
        out.append(row("deletes", Integer.toString(result.deletes())));
        out.append(row("builds", Integer.toString(result.builds())));
        out.append(row("sorts", Integer.toString(result.sorts())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("swaps", Long.toString(result.swaps())));
        out.append(row("siftUps", Long.toString(result.siftUps())));
        out.append(row("siftDowns", Long.toString(result.siftDowns())));
        out.append(row("reallocations", Long.toString(result.reallocations())));
        out.append(row("entries", Engine.formatEntries(result.entries())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"variant\": ").append(jsonQuote(result.variant())).append(",\n");
        out.append("  \"size\": ").append(result.size()).append(",\n");
        out.append("  \"peakSize\": ").append(result.peakSize()).append(",\n");
        out.append("  \"capacity\": ").append(result.capacity()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"pushes\": ").append(result.pushes()).append(",\n");
        out.append("  \"pops\": ").append(result.pops()).append(",\n");
        out.append("  \"deletes\": ").append(result.deletes()).append(",\n");
        out.append("  \"builds\": ").append(result.builds()).append(",\n");
        out.append("  \"sorts\": ").append(result.sorts()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"swaps\": ").append(result.swaps()).append(",\n");
        out.append("  \"siftUps\": ").append(result.siftUps()).append(",\n");
        out.append("  \"siftDowns\": ").append(result.siftDowns()).append(",\n");
        out.append("  \"reallocations\": ").append(result.reallocations()).append(",\n");
        out.append("  \"entries\": ").append(entriesJson(result.entries())).append('\n');
        out.append("}\n");
        return out.toString();
    }
}
