import java.util.List;
import java.util.Map;
import java.util.TreeSet;

/**
 * Day 6 — rendering results: one per line, or as JSON.
 *
 * <p>Laid out by rules written down here rather than by a formatting library,
 * so the Python and C versions reproduce them byte for byte:
 *
 * <ul>
 *   <li>plain text: one formatted result per line, nothing else; a program of
 *       assignments only prints nothing;</li>
 *   <li>JSON: an object with {@code results} (an array of the formatted values
 *       as strings) and {@code variables} (an object of name to formatted
 *       value, names sorted in code point order). An empty array or object
 *       stays on one line.</li>
 * </ul>
 */
public final class Report {

    private Report() {
        // utility class
    }

    /** Quotes {@code text} as a JSON string, keeping non-ASCII text readable. */
    public static String jsonQuote(String text) {
        StringBuilder out = new StringBuilder();
        out.append('"');
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            switch (c) {
                case '"':
                    out.append("\\\"");
                    break;
                case '\\':
                    out.append("\\\\");
                    break;
                case '\n':
                    out.append("\\n");
                    break;
                case '\r':
                    out.append("\\r");
                    break;
                case '\t':
                    out.append("\\t");
                    break;
                case '\b':
                    out.append("\\b");
                    break;
                case '\f':
                    out.append("\\f");
                    break;
                default:
                    if (c < 0x20) {
                        out.append(String.format("\\u%04x", (int) c));
                    } else {
                        out.append(c);
                    }
            }
        }
        out.append('"');
        return out.toString();
    }

    /** Renders the results as plain text, each on its own line. */
    public static String renderText(List<String> results) {
        StringBuilder out = new StringBuilder();
        for (String result : results) {
            out.append(result).append('\n');
        }
        return out.toString();
    }

    /** Renders results and variables as JSON, ending with a newline. */
    public static String renderJson(List<String> results, Map<String, String> variables) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        if (results.isEmpty()) {
            out.append("  \"results\": [],\n");
        } else {
            out.append("  \"results\": [\n");
            for (int i = 0; i < results.size(); i++) {
                out.append("    ").append(jsonQuote(results.get(i)));
                out.append(i + 1 < results.size() ? ",\n" : "\n");
            }
            out.append("  ],\n");
        }

        TreeSet<String> names = new TreeSet<>(variables.keySet());
        if (names.isEmpty()) {
            out.append("  \"variables\": {}\n");
        } else {
            out.append("  \"variables\": {\n");
            int index = 0;
            for (String name : names) {
                out.append("    ").append(jsonQuote(name)).append(": ")
                        .append(jsonQuote(variables.get(name)));
                index++;
                out.append(index < names.size() ? ",\n" : "\n");
            }
            out.append("  }\n");
        }
        out.append("}\n");
        return out.toString();
    }
}
