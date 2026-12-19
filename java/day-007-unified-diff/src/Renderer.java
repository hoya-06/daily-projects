import java.util.List;

/**
 * Day 7 — rendering the three output forms byte for byte.
 *
 * <p>The rules mirror the Python version: a unified diff (empty when the
 * files are identical) with {@code ---}/{@code +++} headers, {@code @@ ... @@}
 * hunk headers and {@code \ No newline at end of file} markers; a key/value
 * stats report padded to 12 columns plus one indented row per hunk; and a
 * pretty-printed JSON object with the counts and hunk list.
 */
public final class Renderer {

    /** Printed after a line that has no terminator. */
    public static final String NO_NEWLINE_MARKER = "\\ No newline at end of file";

    private static final char[] HEX = "0123456789abcdef".toCharArray();

    private Renderer() {
        // utility class
    }

    /** Quotes {@code text} as a JSON string, keeping non-ASCII text readable. */
    public static String jsonQuote(String text) {
        StringBuilder out = new StringBuilder(text.length() + 2);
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
                        out.append("\\u00")
                                .append(HEX[(c >> 4) & 0xF])
                                .append(HEX[c & 0xF]);
                    } else {
                        out.append(c);
                    }
                }
            }
        }
        out.append('"');
        return out.toString();
    }

    /** Renders the unified diff; empty when the files are identical. */
    public static String renderDiff(DiffSummary summary, List<Op> ops) {
        if (summary.hunks().isEmpty()) {
            return "";
        }
        StringBuilder out = new StringBuilder();
        out.append("--- ").append(summary.oldName()).append('\n');
        out.append("+++ ").append(summary.newName()).append('\n');
        for (Hunk hunk : summary.hunks()) {
            out.append(hunk.header()).append('\n');
            for (int index = hunk.rangeStart(); index < hunk.rangeEnd(); index++) {
                Op op = ops.get(index);
                out.append(op.kind()).append(op.line().text()).append('\n');
                if (!op.line().newline()) {
                    out.append(NO_NEWLINE_MARKER).append('\n');
                }
            }
        }
        return out.toString();
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(DiffSummary summary) {
        StringBuilder out = new StringBuilder();
        row(out, "old", summary.oldName());
        row(out, "new", summary.newName());
        row(out, "identical", summary.identical() ? "yes" : "no");
        row(out, "context", Integer.toString(summary.context()));
        row(out, "oldLines", Integer.toString(summary.oldLines()));
        row(out, "newLines", Integer.toString(summary.newLines()));
        row(out, "added", Integer.toString(summary.added()));
        row(out, "removed", Integer.toString(summary.removed()));
        row(out, "unchanged", Integer.toString(summary.unchanged()));
        row(out, "hunks", Integer.toString(summary.hunks().size()));
        int number = 1;
        for (Hunk hunk : summary.hunks()) {
            out.append("  hunk ").append(number)
                    .append("  ").append(hunk.header())
                    .append("  added ").append(hunk.added())
                    .append(" removed ").append(hunk.removed()).append('\n');
            number++;
        }
        return out.toString();
    }

    private static void row(StringBuilder out, String key, String value) {
        out.append(key);
        for (int index = key.length(); index < 12; index++) {
            out.append(' ');
        }
        out.append("  ").append(value).append('\n');
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(DiffSummary summary) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"old\": ").append(jsonQuote(summary.oldName())).append(",\n");
        out.append("  \"new\": ").append(jsonQuote(summary.newName())).append(",\n");
        out.append("  \"identical\": ").append(summary.identical() ? "true" : "false")
                .append(",\n");
        out.append("  \"context\": ").append(summary.context()).append(",\n");
        out.append("  \"oldLines\": ").append(summary.oldLines()).append(",\n");
        out.append("  \"newLines\": ").append(summary.newLines()).append(",\n");
        out.append("  \"added\": ").append(summary.added()).append(",\n");
        out.append("  \"removed\": ").append(summary.removed()).append(",\n");
        out.append("  \"unchanged\": ").append(summary.unchanged()).append(",\n");
        out.append("  \"hunkCount\": ").append(summary.hunks().size()).append(",\n");
        if (summary.hunks().isEmpty()) {
            out.append("  \"hunks\": []\n");
        } else {
            out.append("  \"hunks\": [\n");
            for (int index = 0; index < summary.hunks().size(); index++) {
                Hunk hunk = summary.hunks().get(index);
                out.append("    {\n");
                out.append("      \"oldStart\": ").append(hunk.oldStart()).append(",\n");
                out.append("      \"oldCount\": ").append(hunk.oldCount()).append(",\n");
                out.append("      \"newStart\": ").append(hunk.newStart()).append(",\n");
                out.append("      \"newCount\": ").append(hunk.newCount()).append(",\n");
                out.append("      \"added\": ").append(hunk.added()).append(",\n");
                out.append("      \"removed\": ").append(hunk.removed()).append('\n');
                out.append("    }");
                if (index + 1 < summary.hunks().size()) {
                    out.append(',');
                }
                out.append('\n');
            }
            out.append("  ]\n");
        }
        out.append("}\n");
        return out.toString();
    }
}
