/**
 * Day 14 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with {@code lastMstWeight}, which shows {@code -} until an {@code mst}
 * command has run (and after {@code clear}). The JSON report is
 * pretty-printed with the same fields; {@code lastMstWeight} is {@code null}
 * until an {@code mst} command has run. Both reports are pure ASCII.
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

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("vertices", Integer.toString(result.vertices())));
        out.append(row("peakVertices", Integer.toString(result.peakVertices())));
        out.append(row("edges", Integer.toString(result.edges())));
        out.append(row("componentCount", Integer.toString(result.componentCount())));
        out.append(row("operations", Long.toString(result.operations())));
        out.append(row("adds", Long.toString(result.adds())));
        out.append(row("unions", Long.toString(result.unions())));
        out.append(row("noops", Long.toString(result.noops())));
        out.append(row("finds", Long.toString(result.finds())));
        out.append(row("findSteps", Long.toString(result.findSteps())));
        out.append(row("pathCompressions", Long.toString(result.pathCompressions())));
        out.append(row("mstRuns", Long.toString(result.mstRuns())));
        out.append(row("sorts", Long.toString(result.sorts())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("edgesExamined", Long.toString(result.edgesExamined())));
        out.append(row("edgesAccepted", Long.toString(result.edgesAccepted())));
        out.append(row("lastMstWeight",
                result.lastMstWeight() == null ? "-" : Long.toString(result.lastMstWeight())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"vertices\": ").append(result.vertices()).append(",\n");
        out.append("  \"peakVertices\": ").append(result.peakVertices()).append(",\n");
        out.append("  \"edges\": ").append(result.edges()).append(",\n");
        out.append("  \"componentCount\": ").append(result.componentCount()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"adds\": ").append(result.adds()).append(",\n");
        out.append("  \"unions\": ").append(result.unions()).append(",\n");
        out.append("  \"noops\": ").append(result.noops()).append(",\n");
        out.append("  \"finds\": ").append(result.finds()).append(",\n");
        out.append("  \"findSteps\": ").append(result.findSteps()).append(",\n");
        out.append("  \"pathCompressions\": ").append(result.pathCompressions()).append(",\n");
        out.append("  \"mstRuns\": ").append(result.mstRuns()).append(",\n");
        out.append("  \"sorts\": ").append(result.sorts()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"edgesExamined\": ").append(result.edgesExamined()).append(",\n");
        out.append("  \"edgesAccepted\": ").append(result.edgesAccepted()).append(",\n");
        out.append("  \"lastMstWeight\": ")
                .append(result.lastMstWeight() == null
                        ? "null" : Long.toString(result.lastMstWeight()))
                .append('\n');
        out.append("}\n");
        return out.toString();
    }
}
