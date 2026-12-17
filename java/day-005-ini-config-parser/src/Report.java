/**
 * Day 5 — the outputs: the summary report and the value a query selects.
 *
 * <p>Laid out by rules written down here rather than by a formatting library, so
 * the Python and C versions can reproduce them byte for byte:
 *
 * <ul>
 *   <li>the summary text pads its labels to 16 characters and puts one space
 *       after; the two key-count lines are indented two spaces and padded to 14,
 *       which puts their numbers in the same column;
 *   <li>JSON is written with one object per line, keys in a fixed order, and
 *       non-ASCII text left readable;
 *   <li>a section line reads {@code section          [name] 3 keys}, with
 *       {@code (global)} for the unnamed section and a singular {@code 1 key}
 *       when there is one.
 * </ul>
 */
public final class Report {

    /** Width of the summary labels. */
    private static final int LABEL_WIDTH = 16;

    /** Width of the indented key-count labels. */
    private static final int COUNT_LABEL_WIDTH = 14;

    private Report() {
        // utility class
    }

    /** Quotes {@code text} as a JSON string, keeping non-ASCII text readable. */
    public static String jsonQuote(String text) {
        StringBuilder out = new StringBuilder(text.length() + 2);
        out.append('"');
        for (int index = 0; index < text.length(); index++) {
            char character = text.charAt(index);
            switch (character) {
                case '"' -> out.append("\\\"");
                case '\\' -> out.append("\\\\");
                case '\n' -> out.append("\\n");
                case '\r' -> out.append("\\r");
                case '\t' -> out.append("\\t");
                case '\b' -> out.append("\\b");
                case '\f' -> out.append("\\f");
                default -> {
                    if (character < 0x20) {
                        out.append(String.format("\\u%04x", (int) character));
                    } else {
                        out.append(character);
                    }
                }
            }
        }
        out.append('"');
        return out.toString();
    }

    private static String pad(String text, int width) {
        StringBuilder padded = new StringBuilder(text);
        while (padded.length() < width) {
            padded.append(' ');
        }
        return padded.toString();
    }

    private static String label(String text) {
        return pad(text, LABEL_WIDTH) + " ";
    }

    /** Renders the human-readable summary, ending with a newline. */
    public static String renderText(Summary summary) {
        StringBuilder out = new StringBuilder();
        for (String source : summary.sources()) {
            out.append(label("source")).append(source).append('\n');
        }
        out.append(label("sections")).append(summary.sectionCount()).append('\n');
        out.append(label("keys")).append(summary.keyCount()).append('\n');
        out.append("  ").append(pad("global", COUNT_LABEL_WIDTH)).append(' ')
                .append(summary.globalKeyCount()).append('\n');
        out.append("  ").append(pad("section", COUNT_LABEL_WIDTH)).append(' ')
                .append(summary.sectionKeyCount()).append('\n');
        out.append(label("integers")).append(summary.typeCount(Value.Kind.INTEGER.ordinal()))
                .append('\n');
        out.append(label("decimals")).append(summary.typeCount(Value.Kind.DECIMAL.ordinal()))
                .append('\n');
        out.append(label("booleans")).append(summary.typeCount(Value.Kind.BOOLEAN.ordinal()))
                .append('\n');
        out.append(label("strings")).append(summary.typeCount(Value.Kind.STRING.ordinal()))
                .append('\n');
        out.append(label("overrides")).append(summary.overrides()).append('\n');

        if (summary.longestKey() == null) {
            out.append(label("longestKey")).append("-\n");
        } else {
            out.append(label("longestKey")).append(summary.longestKeyLength()).append("  ")
                    .append(jsonQuote(Summary.preview(summary.longestKey()))).append('\n');
        }
        if (summary.longestValue() == null) {
            out.append(label("longestValue")).append("-\n");
        } else {
            out.append(label("longestValue")).append(summary.longestValueLength()).append("  ")
                    .append(jsonQuote(Summary.preview(summary.longestValue()))).append('\n');
        }

        for (Summary.SectionCount section : summary.sections()) {
            String name = section.name() == null ? "(global)" : "[" + section.name() + "]";
            String noun = section.keys() == 1 ? "key" : "keys";
            out.append(label("section")).append(name).append(' ')
                    .append(section.keys()).append(' ').append(noun).append('\n');
        }
        return out.toString();
    }

    /** Renders the same summary as JSON, ending with a newline. */
    public static String renderJson(Summary summary) {
        StringBuilder sources = new StringBuilder();
        for (int index = 0; index < summary.sources().size(); index++) {
            if (index > 0) {
                sources.append(", ");
            }
            sources.append(jsonQuote(summary.sources().get(index)));
        }

        StringBuilder types = new StringBuilder();
        Value.Kind[] kinds = Value.Kind.values();
        for (int index = 0; index < kinds.length; index++) {
            if (index > 0) {
                types.append(", ");
            }
            types.append(jsonQuote(kinds[index].label())).append(": ")
                    .append(summary.typeCount(index));
        }

        String longestKey = summary.longestKey() == null
                ? "null"
                : "{\"path\": " + jsonQuote(summary.longestKey())
                        + ", \"length\": " + summary.longestKeyLength() + "}";
        String longestValue = summary.longestValue() == null
                ? "null"
                : "{\"text\": " + jsonQuote(summary.longestValue())
                        + ", \"length\": " + summary.longestValueLength() + "}";

        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"sources\": [").append(sources).append("],\n");
        out.append("  \"sectionCount\": ").append(summary.sectionCount()).append(",\n");
        out.append("  \"keyCount\": ").append(summary.keyCount()).append(",\n");
        out.append("  \"globalKeyCount\": ").append(summary.globalKeyCount()).append(",\n");
        out.append("  \"sectionKeyCount\": ").append(summary.sectionKeyCount()).append(",\n");
        out.append("  \"typeCounts\": {").append(types).append("},\n");
        out.append("  \"overrides\": ").append(summary.overrides()).append(",\n");
        out.append("  \"longestKey\": ").append(longestKey).append(",\n");
        out.append("  \"longestValue\": ").append(longestValue).append(",\n");

        if (summary.sections().isEmpty()) {
            out.append("  \"sections\": []\n");
        } else {
            out.append("  \"sections\": [\n");
            for (int index = 0; index < summary.sections().size(); index++) {
                Summary.SectionCount section = summary.sections().get(index);
                String name = section.name() == null ? "null" : jsonQuote(section.name());
                out.append("    {\"name\": ").append(name).append(", \"keys\": ")
                        .append(section.keys()).append('}');
                out.append(index + 1 < summary.sections().size() ? ",\n" : "\n");
            }
            out.append("  ]\n");
        }
        out.append("}\n");
        return out.toString();
    }

    /**
     * Renders a selected value, ending with a newline.
     *
     * <p>Without {@code asJson} every kind prints the text that was written: a
     * string decoded, a number as its literal, a boolean as its word. With it the
     * value becomes JSON, so a string is quoted and a number or boolean is bare.
     */
    public static String renderValue(Value value, boolean asJson) {
        if (asJson && value.kind() == Value.Kind.STRING) {
            return jsonQuote(value.text()) + "\n";
        }
        return value.text() + "\n";
    }
}
