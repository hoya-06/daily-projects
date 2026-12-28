import java.util.List;

/**
 * Day 16 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with {@code lastCapacity}, {@code lastValue}, {@code lastWeight} and
 * {@code lastChosen}, which show {@code -} until a solve or table command has
 * completed (and after {@code clear}). The JSON report is pretty-printed with
 * the same fields; absent values are {@code null} and {@code lastChosen} is a
 * one-line array of JSON strings. Non-ASCII text stays readable.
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
        return names == null ? "-" : Knapsack.formatNames(names);
    }

    private static String number(Long value) {
        return value == null ? "-" : Long.toString(value);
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
        out.append(row("items", Integer.toString(result.items())));
        out.append(row("peakItems", Integer.toString(result.peakItems())));
        out.append(row("operations", Long.toString(result.operations())));
        out.append(row("adds", Long.toString(result.adds())));
        out.append(row("removes", Long.toString(result.removes())));
        out.append(row("solves", Long.toString(result.solves())));
        out.append(row("dpCells", Long.toString(result.dpCells())));
        out.append(row("transitions", Long.toString(result.transitions())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("lastCapacity", number(result.lastCapacity())));
        out.append(row("lastValue", number(result.lastValue())));
        out.append(row("lastWeight", number(result.lastWeight())));
        out.append(row("lastChosen", namesStats(result.lastChosen())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"items\": ").append(result.items()).append(",\n");
        out.append("  \"peakItems\": ").append(result.peakItems()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"adds\": ").append(result.adds()).append(",\n");
        out.append("  \"removes\": ").append(result.removes()).append(",\n");
        out.append("  \"solves\": ").append(result.solves()).append(",\n");
        out.append("  \"dpCells\": ").append(result.dpCells()).append(",\n");
        out.append("  \"transitions\": ").append(result.transitions()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"lastCapacity\": ")
                .append(result.lastCapacity() == null
                        ? "null" : Long.toString(result.lastCapacity()))
                .append(",\n");
        out.append("  \"lastValue\": ")
                .append(result.lastValue() == null
                        ? "null" : Long.toString(result.lastValue()))
                .append(",\n");
        out.append("  \"lastWeight\": ")
                .append(result.lastWeight() == null
                        ? "null" : Long.toString(result.lastWeight()))
                .append(",\n");
        out.append("  \"lastChosen\": ")
                .append(result.lastChosen() == null ? "null" : namesJson(result.lastChosen()))
                .append('\n');
        out.append("}\n");
        return out.toString();
    }
}
