import java.util.List;

/**
 * Day 13 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with a {@code vertexNames} row listing every vertex in Unicode code-point
 * order ({@code [a, b]}). The JSON report is pretty-printed; {@code vertexNames}
 * is a one-line array of JSON strings in code-point order. Only JSON's
 * mandatory escapes are used so non-ASCII text stays readable.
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
        int width = KeyOrder.codePointLength(key);
        StringBuilder out = new StringBuilder(key);
        for (int i = width; i < KEY_WIDTH; i++) {
            out.append(' ');
        }
        return out.toString();
    }

    private static String row(String key, String value) {
        return padKey(key) + "  " + value + "\n";
    }

    private static String namesJson(List<String> names) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < names.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(jsonQuote(names.get(index)));
        }
        return out.append(']').toString();
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("variant", result.variant()));
        out.append(row("vertices", Integer.toString(result.vertices())));
        out.append(row("peakVertices", Integer.toString(result.peakVertices())));
        out.append(row("edges", Integer.toString(result.edges())));
        out.append(row("peakEdges", Integer.toString(result.peakEdges())));
        out.append(row("operations", Integer.toString(result.operations())));
        out.append(row("adds", Long.toString(result.adds())));
        out.append(row("removes", Long.toString(result.removes())));
        out.append(row("lookups", Long.toString(result.lookups())));
        out.append(row("traversals", Long.toString(result.traversals())));
        out.append(row("dijkstraRuns", Long.toString(result.dijkstraRuns())));
        out.append(row("relaxations", Long.toString(result.relaxations())));
        out.append(row("heapPushes", Long.toString(result.heapPushes())));
        out.append(row("heapPops", Long.toString(result.heapPops())));
        out.append(row("vertexNames", Engine.formatNames(result.vertexNames())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"variant\": ").append(jsonQuote(result.variant())).append(",\n");
        out.append("  \"vertices\": ").append(result.vertices()).append(",\n");
        out.append("  \"peakVertices\": ").append(result.peakVertices()).append(",\n");
        out.append("  \"edges\": ").append(result.edges()).append(",\n");
        out.append("  \"peakEdges\": ").append(result.peakEdges()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"adds\": ").append(result.adds()).append(",\n");
        out.append("  \"removes\": ").append(result.removes()).append(",\n");
        out.append("  \"lookups\": ").append(result.lookups()).append(",\n");
        out.append("  \"traversals\": ").append(result.traversals()).append(",\n");
        out.append("  \"dijkstraRuns\": ").append(result.dijkstraRuns()).append(",\n");
        out.append("  \"relaxations\": ").append(result.relaxations()).append(",\n");
        out.append("  \"heapPushes\": ").append(result.heapPushes()).append(",\n");
        out.append("  \"heapPops\": ").append(result.heapPops()).append(",\n");
        out.append("  \"vertexNames\": ").append(namesJson(result.vertexNames())).append('\n');
        out.append("}\n");
        return out.toString();
    }
}
