/**
 * Day 17 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces and ends
 * with {@code lastDistance}, which shows {@code -} until a DP command has
 * completed (and after {@code clear}). The JSON report is pretty-printed with
 * the same fields; the absent distance is {@code null}. Non-ASCII text stays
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
        out.append(row("runs", Long.toString(result.runs())));
        out.append(row("dpCells", Long.toString(result.dpCells())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("matches", Long.toString(result.matches())));
        out.append(row("substitutions", Long.toString(result.substitutions())));
        out.append(row("deletions", Long.toString(result.deletions())));
        out.append(row("insertions", Long.toString(result.insertions())));
        out.append(row("lastDistance", result.lastDistance() == null
                ? "-" : Long.toString(result.lastDistance())));
        out.append(row("lenA", Integer.toString(result.lenA())));
        out.append(row("lenB", Integer.toString(result.lenB())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"runs\": ").append(result.runs()).append(",\n");
        out.append("  \"dpCells\": ").append(result.dpCells()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"matches\": ").append(result.matches()).append(",\n");
        out.append("  \"substitutions\": ").append(result.substitutions()).append(",\n");
        out.append("  \"deletions\": ").append(result.deletions()).append(",\n");
        out.append("  \"insertions\": ").append(result.insertions()).append(",\n");
        out.append("  \"lastDistance\": ")
                .append(result.lastDistance() == null
                        ? "null" : Long.toString(result.lastDistance()))
                .append(",\n");
        out.append("  \"lenA\": ").append(result.lenA()).append(",\n");
        out.append("  \"lenB\": ").append(result.lenB()).append('\n');
        out.append("}\n");
        return out.toString();
    }
}
