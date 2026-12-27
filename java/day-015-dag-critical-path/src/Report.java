import java.util.List;

/**
 * Day 15 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and
 * ends with {@code lastDuration}, {@code lastOrder} and
 * {@code lastCriticalPath}, which show {@code -} until a run has produced
 * them (and after {@code clear}). The JSON report is pretty-printed with the
 * same fields; absent values are {@code null} and name lists are one-line
 * arrays of JSON strings. Non-ASCII text stays readable.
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

    private static String namesStats(List<String> names) {
        return names == null ? "-" : DagGraph.formatNames(names);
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

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("vertices", Integer.toString(result.vertices())));
        out.append(row("peakVertices", Integer.toString(result.peakVertices())));
        out.append(row("edges", Integer.toString(result.edges())));
        out.append(row("peakEdges", Integer.toString(result.peakEdges())));
        out.append(row("operations", Long.toString(result.operations())));
        out.append(row("adds", Long.toString(result.adds())));
        out.append(row("topoRuns", Long.toString(result.topoRuns())));
        out.append(row("scheduleRuns", Long.toString(result.scheduleRuns())));
        out.append(row("criticalRuns", Long.toString(result.criticalRuns())));
        out.append(row("heapPushes", Long.toString(result.heapPushes())));
        out.append(row("heapPops", Long.toString(result.heapPops())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("edgesExamined", Long.toString(result.edgesExamined())));
        out.append(row("lastDuration",
                result.lastDuration() == null ? "-" : Long.toString(result.lastDuration())));
        out.append(row("lastOrder", namesStats(result.lastOrder())));
        out.append(row("lastCriticalPath", namesStats(result.lastCriticalPath())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"vertices\": ").append(result.vertices()).append(",\n");
        out.append("  \"peakVertices\": ").append(result.peakVertices()).append(",\n");
        out.append("  \"edges\": ").append(result.edges()).append(",\n");
        out.append("  \"peakEdges\": ").append(result.peakEdges()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"adds\": ").append(result.adds()).append(",\n");
        out.append("  \"topoRuns\": ").append(result.topoRuns()).append(",\n");
        out.append("  \"scheduleRuns\": ").append(result.scheduleRuns()).append(",\n");
        out.append("  \"criticalRuns\": ").append(result.criticalRuns()).append(",\n");
        out.append("  \"heapPushes\": ").append(result.heapPushes()).append(",\n");
        out.append("  \"heapPops\": ").append(result.heapPops()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"edgesExamined\": ").append(result.edgesExamined()).append(",\n");
        out.append("  \"lastDuration\": ")
                .append(result.lastDuration() == null
                        ? "null" : Long.toString(result.lastDuration()))
                .append(",\n");
        out.append("  \"lastOrder\": ")
                .append(result.lastOrder() == null ? "null" : namesJson(result.lastOrder()))
                .append(",\n");
        out.append("  \"lastCriticalPath\": ")
                .append(result.lastCriticalPath() == null
                        ? "null" : namesJson(result.lastCriticalPath()))
                .append('\n');
        out.append("}\n");
        return out.toString();
    }
}
