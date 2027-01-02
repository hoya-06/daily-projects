/**
 * Day 021 — rendering the two statistical reports byte for byte.
 *
 * <p>The stats report pads keys to 20 columns followed by two spaces.
 * {@code lastScheduleCount} and {@code lastWeightedValue} show {@code -}
 * until their command has completed (and after any {@code add},
 * {@code remove} or {@code clear}). The JSON report is pretty-printed with
 * the same fields; an absent last result is {@code null}.
 */
public final class Report {

    /** Width of the key column in the stats report. */
    public static final int KEY_WIDTH = 20;

    private Report() {
        // utility class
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

    private static String optional(Long value) {
        return value == null ? "-" : Long.toString(value);
    }

    private static String optionalJson(Long value) {
        return value == null ? "null" : Long.toString(value);
    }

    /** Renders the human-readable summary printed by {@code --stats}. */
    public static String renderStats(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append(row("operations", Long.toString(result.operations())));
        out.append(row("adds", Long.toString(result.adds())));
        out.append(row("removes", Long.toString(result.removes())));
        out.append(row("sorts", Long.toString(result.sorts())));
        out.append(row("comparisons", Long.toString(result.comparisons())));
        out.append(row("schedules", Long.toString(result.schedules())));
        out.append(row("weighteds", Long.toString(result.weighteds())));
        out.append(row("merges", Long.toString(result.merges())));
        out.append(row("intervalCount", Integer.toString(result.intervalCount())));
        out.append(row("peakIntervals", Integer.toString(result.peakIntervals())));
        out.append(row("lastScheduleCount", optional(result.lastScheduleCount())));
        out.append(row("lastWeightedValue", optional(result.lastWeightedValue())));
        return out.toString();
    }

    /** Renders the {@code --json} report, ending with a newline. */
    public static String renderJson(RunResult result) {
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"operations\": ").append(result.operations()).append(",\n");
        out.append("  \"adds\": ").append(result.adds()).append(",\n");
        out.append("  \"removes\": ").append(result.removes()).append(",\n");
        out.append("  \"sorts\": ").append(result.sorts()).append(",\n");
        out.append("  \"comparisons\": ").append(result.comparisons()).append(",\n");
        out.append("  \"schedules\": ").append(result.schedules()).append(",\n");
        out.append("  \"weighteds\": ").append(result.weighteds()).append(",\n");
        out.append("  \"merges\": ").append(result.merges()).append(",\n");
        out.append("  \"intervalCount\": ").append(result.intervalCount()).append(",\n");
        out.append("  \"peakIntervals\": ").append(result.peakIntervals()).append(",\n");
        out.append("  \"lastScheduleCount\": ")
                .append(optionalJson(result.lastScheduleCount())).append(",\n");
        out.append("  \"lastWeightedValue\": ")
                .append(optionalJson(result.lastWeightedValue())).append('\n');
        out.append("}\n");
        return out.toString();
    }
}
