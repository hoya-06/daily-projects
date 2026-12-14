import java.util.List;
import java.util.Locale;

/**
 * Day 2 — rendering an analysis as plain text or as JSON.
 *
 * <p>Both renderers are deterministic: same input and options, same bytes.
 * That is what lets the Python, Java and C versions be compared with
 * {@code diff}, and it is why the padding is computed from code point counts
 * instead of using {@code String.format("%-20s")}, which pads by UTF-16 units.
 */
public final class Report {

    /** Width of the label column in the text report. */
    static final int LABEL_WIDTH = 12;

    /** Minimum width of the word column; longer words widen it. */
    static final int MIN_WORD_WIDTH = 20;

    /** Width of the count column. */
    static final int COUNT_WIDTH = 5;

    private Report() {
        // utility class
    }

    /** The human-readable report, ending with a newline. */
    public static String renderText(Analysis analysis) {
        TextMetrics metrics = analysis.metrics();
        List<WordFrequency> shown = analysis.shown();

        StringBuilder text = new StringBuilder();
        text.append(labelRow("lines", metrics.lines())).append('\n');
        text.append(labelRow("words", metrics.words())).append('\n');
        text.append(labelRow("characters", metrics.characters())).append('\n');
        text.append(labelRow("bytes", metrics.bytes())).append('\n');
        text.append(labelRow("sentences", metrics.sentences())).append('\n');
        text.append("top ").append(shown.size())
                .append(" words of ").append(analysis.distinct())
                .append(" distinct (").append(analysis.mode()).append("):\n");

        int wordWidth = MIN_WORD_WIDTH;
        for (WordFrequency item : shown) {
            wordWidth = Math.max(wordWidth, (int) TextAnalyzer.countCharacters(item.word()));
        }

        int rank = 1;
        for (WordFrequency item : shown) {
            text.append("  ").append(rank++).append(". ")
                    .append(padRight(item.word(), wordWidth))
                    .append(padLeft(Long.toString(item.count()), COUNT_WIDTH))
                    .append('\n');
        }
        return text.toString();
    }

    /** The same report as a JSON object, ending with a newline. */
    public static String renderJson(Analysis analysis) {
        TextMetrics metrics = analysis.metrics();
        List<WordFrequency> shown = analysis.shown();

        StringBuilder json = new StringBuilder();
        json.append("{\n");
        json.append("  \"input\": ").append(jsonString(analysis.source())).append(",\n");
        json.append("  \"lines\": ").append(metrics.lines()).append(",\n");
        json.append("  \"words\": ").append(metrics.words()).append(",\n");
        json.append("  \"characters\": ").append(metrics.characters()).append(",\n");
        json.append("  \"bytes\": ").append(metrics.bytes()).append(",\n");
        json.append("  \"sentences\": ").append(metrics.sentences()).append(",\n");
        json.append("  \"distinctWords\": ").append(analysis.distinct()).append(",\n");
        json.append("  \"top\": ").append(analysis.top()).append(",\n");
        json.append("  \"ignoreCase\": ").append(analysis.ignoreCase() ? "true" : "false").append(",\n");

        if (shown.isEmpty()) {
            json.append("  \"wordFrequencies\": []\n");
        } else {
            json.append("  \"wordFrequencies\": [\n");
            for (int index = 0; index < shown.size(); index++) {
                WordFrequency item = shown.get(index);
                json.append("    {\"word\": ").append(jsonString(item.word()))
                        .append(", \"count\": ").append(item.count()).append('}');
                json.append(index + 1 < shown.size() ? ",\n" : "\n");
            }
            json.append("  ]\n");
        }

        json.append("}\n");
        return json.toString();
    }

    /** Quotes {@code value} as a JSON string, leaving non-ASCII text readable. */
    public static String jsonString(String value) {
        StringBuilder quoted = new StringBuilder(value.length() + 2);
        quoted.append('"');
        for (int index = 0; index < value.length(); index++) {
            char ch = value.charAt(index);
            switch (ch) {
                case '"' -> quoted.append("\\\"");
                case '\\' -> quoted.append("\\\\");
                case '\b' -> quoted.append("\\b");
                case '\f' -> quoted.append("\\f");
                case '\n' -> quoted.append("\\n");
                case '\r' -> quoted.append("\\r");
                case '\t' -> quoted.append("\\t");
                default -> {
                    if (ch < ' ' || ch == '\u007f') {
                        quoted.append(String.format(Locale.ROOT, "\\u%04x", (int) ch));
                    } else {
                        quoted.append(ch);
                    }
                }
            }
        }
        quoted.append('"');
        return quoted.toString();
    }

    /** Pads {@code text} on the right to {@code width} code points. */
    public static String padRight(String text, int width) {
        long length = TextAnalyzer.countCharacters(text);
        if (length >= width) {
            return text;
        }
        return text + " ".repeat((int) (width - length));
    }

    /** Pads {@code text} on the left to {@code width} characters. */
    public static String padLeft(String text, int width) {
        if (text.length() >= width) {
            return text;
        }
        return " ".repeat(width - text.length()) + text;
    }

    private static String labelRow(String label, long value) {
        return padRight(label, LABEL_WIDTH) + value;
    }
}
