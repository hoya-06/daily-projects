import java.util.ArrayList;
import java.util.List;
import java.util.Set;

/**
 * Day 3 — the two reports: a table for people, JSON for programs.
 *
 * <p>Both are pure functions of a {@link TableProfile}, laid out by rules written
 * down here rather than by a formatting library, so the Python and C versions can
 * reproduce them byte for byte:
 *
 * <ul>
 *   <li>the summary block pads its labels to ten characters and puts one space
 *       after;</li>
 *   <li>the table is joined by two spaces, the name and type columns are padded
 *       on the right, and every number is padded on the left;</li>
 *   <li>widths are measured in Unicode code points, not in {@code char}s and not
 *       in bytes;</li>
 *   <li>JSON is written with one object per line, keys in a fixed order, and
 *       non-ASCII text left readable.</li>
 * </ul>
 */
public final class Report {

    /** Width the summary block pads its labels to. */
    private static final int SUMMARY_LABEL_WIDTH = 10;

    /** Two spaces between table columns. */
    private static final String COLUMN_GAP = "  ";

    private Report() {
        // utility class
    }

    /** Renders the human-readable report, ending with a newline. */
    public static String renderText(TableProfile profile) {
        StringBuilder out = new StringBuilder();
        out.append(summary("input", profile.source())).append('\n');
        out.append(summary("delimiter", describeDelimiter(profile.delimiter()))).append('\n');
        out.append(summary("rows", Long.toString(profile.rows()))).append('\n');
        out.append(summary("columns", Integer.toString(profile.columns().size()))).append('\n');
        out.append('\n');

        List<List<String>> rows = new ArrayList<>();
        rows.add(tableHeader(profile.includeStats()));
        for (ColumnProfile column : profile.columns()) {
            rows.add(tableRow(column, profile.includeStats()));
        }

        int width = rows.get(0).size();
        int[] widths = new int[width];
        for (List<String> row : rows) {
            for (int index = 0; index < width; index++) {
                widths[index] = Math.max(widths[index], width(row.get(index)));
            }
        }

        Set<Integer> rightAligned = rightAlignedColumns(profile.includeStats());
        for (List<String> row : rows) {
            StringBuilder line = new StringBuilder();
            for (int index = 0; index < width; index++) {
                if (index > 0) {
                    line.append(COLUMN_GAP);
                }
                String cell = row.get(index);
                line.append(rightAligned.contains(index) ? padLeft(cell, widths[index]) : padRight(cell, widths[index]));
            }
            int end = line.length();
            while (end > 0 && line.charAt(end - 1) == ' ') {
                end--;
            }
            out.append(line, 0, end).append('\n');
        }
        return out.toString();
    }

    /** Renders the same profile as JSON, ending with a newline. */
    public static String renderJson(TableProfile profile) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"input\": ").append(jsonString(profile.source())).append(",\n");
        out.append("  \"delimiter\": ").append(jsonString(profile.delimiter())).append(",\n");
        out.append("  \"rows\": ").append(profile.rows()).append(",\n");
        out.append("  \"columns\": ").append(profile.columns().size()).append(",\n");
        out.append("  \"stats\": ").append(profile.includeStats() ? "true" : "false").append(",\n");
        out.append("  \"columnProfiles\": [\n");
        for (int index = 0; index < profile.columns().size(); index++) {
            out.append("    ").append(jsonColumn(profile.columns().get(index), profile.includeStats()));
            out.append(index + 1 < profile.columns().size() ? "," : "").append('\n');
        }
        out.append("  ]\n");
        out.append("}\n");
        return out.toString();
    }

    /** Quotes {@code text} as a JSON string, keeping non-ASCII text readable. */
    public static String jsonString(String text) {
        StringBuilder out = new StringBuilder("\"");
        for (int index = 0; index < text.length(); index++) {
            char ch = text.charAt(index);
            switch (ch) {
                case '"' -> out.append("\\\"");
                case '\\' -> out.append("\\\\");
                case '\n' -> out.append("\\n");
                case '\r' -> out.append("\\r");
                case '\t' -> out.append("\\t");
                case '\b' -> out.append("\\b");
                case '\f' -> out.append("\\f");
                default -> {
                    if (ch < 0x20) {
                        out.append("\\u").append(hex4(ch));
                    } else {
                        out.append(ch);
                    }
                }
            }
        }
        return out.append('"').toString();
    }

    /** The delimiter as it should be printed: a tab shows as {@code \t}. */
    public static String describeDelimiter(String delimiter) {
        if ("\t".equals(delimiter)) {
            return "\\t";
        }
        if (" ".equals(delimiter)) {
            return "space";
        }
        return delimiter;
    }

    private static String summary(String label, String value) {
        return padRight(label, SUMMARY_LABEL_WIDTH) + " " + value;
    }

    private static List<String> tableHeader(boolean includeStats) {
        List<String> header = new ArrayList<>(List.of("column", "type", "count", "empty", "distinct"));
        if (includeStats) {
            header.addAll(List.of("min", "max", "sum", "mean"));
        }
        return header;
    }

    private static List<String> tableRow(ColumnProfile column, boolean includeStats) {
        List<String> row = new ArrayList<>(List.of(
                column.name(),
                column.kind(),
                Long.toString(column.count()),
                Long.toString(column.empty()),
                Long.toString(column.distinct())));
        if (includeStats) {
            if (column.isNumeric()) {
                row.add(column.renderMinimum());
                row.add(column.renderMaximum());
                row.add(column.renderTotal());
                row.add(column.renderMean());
            } else {
                row.addAll(List.of("-", "-", "-", "-"));
            }
        }
        return row;
    }

    private static Set<Integer> rightAlignedColumns(boolean includeStats) {
        return includeStats ? Set.of(2, 3, 4, 5, 6, 7, 8) : Set.of(2, 3, 4);
    }

    private static String jsonColumn(ColumnProfile column, boolean includeStats) {
        StringBuilder out = new StringBuilder("{");
        out.append("\"name\": ").append(jsonString(column.name()));
        out.append(", \"type\": ").append(jsonString(column.kind()));
        out.append(", \"count\": ").append(column.count());
        out.append(", \"empty\": ").append(column.empty());
        out.append(", \"distinct\": ").append(column.distinct());
        if (includeStats && column.isNumeric()) {
            out.append(", \"min\": ").append(column.renderMinimum());
            out.append(", \"max\": ").append(column.renderMaximum());
            out.append(", \"sum\": ").append(column.renderTotal());
            out.append(", \"mean\": ").append(column.renderMean());
        }
        return out.append('}').toString();
    }

    private static int width(String text) {
        return text.codePointCount(0, text.length());
    }

    private static String padRight(String text, int width) {
        StringBuilder out = new StringBuilder(text);
        for (int padding = width - width(text); padding > 0; padding--) {
            out.append(' ');
        }
        return out.toString();
    }

    private static String padLeft(String text, int width) {
        StringBuilder out = new StringBuilder();
        for (int padding = width - width(text); padding > 0; padding--) {
            out.append(' ');
        }
        return out.append(text).toString();
    }

    private static String hex4(char ch) {
        String digits = Integer.toHexString(ch);
        StringBuilder out = new StringBuilder();
        for (int index = digits.length(); index < 4; index++) {
            out.append('0');
        }
        return out.append(digits).toString();
    }
}
