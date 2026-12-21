import java.util.List;

/**
 * Day 9 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 14 columns followed by two spaces and
 * prints {@code -} for the slots that do not apply to a strategy
 * ({@code maxProbe} and {@code tombstones} for chaining, {@code maxChain} for
 * probing). The JSON report is pretty-printed; those slots are {@code null},
 * {@code loadFactor} is a number with three decimals rendered from integer
 * thousandths, and the {@code entries} array holds one-line objects sorted by
 * key in code-point order. Only JSON's mandatory escapes are used so
 * non-ASCII text stays readable.
 */
public final class Report {

    /** Width of the key column in the stats report. */
    public static final int KEY_WIDTH = 14;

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

    private static String nullable(Integer value) {
        return value == null ? "null" : value.toString();
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("strategy", result.strategy()));
        out.append(row("capacity", Integer.toString(result.capacity())));
        out.append(row("size", Integer.toString(result.size())));
        out.append(row("peakSize", Integer.toString(result.peakSize())));
        out.append(row("loadFactor", Engine.formatLoadFactor(result.loadThousandths())));
        out.append(row("operations", Integer.toString(result.operations())));
        out.append(row("puts", Integer.toString(result.puts())));
        out.append(row("overwrites", Integer.toString(result.overwrites())));
        out.append(row("deletes", Integer.toString(result.deletes())));
        out.append(row("lookups", Integer.toString(result.lookups())));
        out.append(row("resizes", Integer.toString(result.resizes())));
        out.append(row("collisions", Integer.toString(result.collisions())));
        out.append(row("probes", Long.toString(result.probes())));
        out.append(row("maxChain", result.maxChain() == null ? "-" : result.maxChain().toString()));
        out.append(row("maxProbe", result.maxProbe() == null ? "-" : result.maxProbe().toString()));
        out.append(row("tombstones",
                result.tombstones() == null ? "-" : result.tombstones().toString()));
        out.append(row("bucketsUsed", Integer.toString(result.bucketsUsed())));
        out.append(row("entries", Engine.formatEntries(result.entries())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"strategy\": ").append(jsonQuote(result.strategy())).append(",\n");
        out.append("  \"capacity\": ").append(result.capacity()).append(",\n");
        out.append("  \"size\": ").append(result.size()).append(",\n");
        out.append("  \"peakSize\": ").append(result.peakSize()).append(",\n");
        out.append("  \"loadFactor\": ")
                .append(Engine.formatLoadFactor(result.loadThousandths())).append(",\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"puts\": ").append(result.puts()).append(",\n");
        out.append("  \"overwrites\": ").append(result.overwrites()).append(",\n");
        out.append("  \"deletes\": ").append(result.deletes()).append(",\n");
        out.append("  \"lookups\": ").append(result.lookups()).append(",\n");
        out.append("  \"resizes\": ").append(result.resizes()).append(",\n");
        out.append("  \"collisions\": ").append(result.collisions()).append(",\n");
        out.append("  \"probes\": ").append(result.probes()).append(",\n");
        out.append("  \"maxChain\": ").append(nullable(result.maxChain())).append(",\n");
        out.append("  \"maxProbe\": ").append(nullable(result.maxProbe())).append(",\n");
        out.append("  \"tombstones\": ").append(nullable(result.tombstones())).append(",\n");
        out.append("  \"bucketsUsed\": ").append(result.bucketsUsed()).append(",\n");
        List<HashTable.Entry> entries = result.entries();
        if (entries.isEmpty()) {
            out.append("  \"entries\": []\n");
        } else {
            out.append("  \"entries\": [\n");
            for (int index = 0; index < entries.size(); index++) {
                HashTable.Entry entry = entries.get(index);
                out.append("    {\"key\": ").append(jsonQuote(entry.key()))
                        .append(", \"value\": ").append(jsonQuote(entry.value())).append('}');
                out.append(index + 1 < entries.size() ? "," : "");
                out.append('\n');
            }
            out.append("  ]\n");
        }
        out.append("}\n");
        return out.toString();
    }
}
