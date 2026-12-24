import java.util.List;

/**
 * Day 12 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with a {@code words} row listing every stored word in Unicode code-point
 * order ({@code [w1, w2]}). The JSON report is pretty-printed; {@code words}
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

    private static String wordsJson(List<String> words) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < words.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(jsonQuote(words.get(index)));
        }
        return out.append(']').toString();
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("size", Integer.toString(result.size())));
        out.append(row("peakSize", Integer.toString(result.peakSize())));
        out.append(row("nodes", Integer.toString(result.nodes())));
        out.append(row("peakNodes", Integer.toString(result.peakNodes())));
        out.append(row("height", Integer.toString(result.height())));
        out.append(row("operations", Integer.toString(result.operations())));
        out.append(row("inserts", Long.toString(result.inserts())));
        out.append(row("duplicates", Long.toString(result.duplicates())));
        out.append(row("deletes", Long.toString(result.deletes())));
        out.append(row("prunedNodes", Long.toString(result.prunedNodes())));
        out.append(row("lookups", Long.toString(result.lookups())));
        out.append(row("builds", Long.toString(result.builds())));
        out.append(row("charsVisited", Long.toString(result.charsVisited())));
        out.append(row("words", Engine.formatWords(result.words())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"size\": ").append(result.size()).append(",\n");
        out.append("  \"peakSize\": ").append(result.peakSize()).append(",\n");
        out.append("  \"nodes\": ").append(result.nodes()).append(",\n");
        out.append("  \"peakNodes\": ").append(result.peakNodes()).append(",\n");
        out.append("  \"height\": ").append(result.height()).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"inserts\": ").append(result.inserts()).append(",\n");
        out.append("  \"duplicates\": ").append(result.duplicates()).append(",\n");
        out.append("  \"deletes\": ").append(result.deletes()).append(",\n");
        out.append("  \"prunedNodes\": ").append(result.prunedNodes()).append(",\n");
        out.append("  \"lookups\": ").append(result.lookups()).append(",\n");
        out.append("  \"builds\": ").append(result.builds()).append(",\n");
        out.append("  \"charsVisited\": ").append(result.charsVisited()).append(",\n");
        out.append("  \"words\": ").append(wordsJson(result.words())).append('\n');
        out.append("}\n");
        return out.toString();
    }
}
