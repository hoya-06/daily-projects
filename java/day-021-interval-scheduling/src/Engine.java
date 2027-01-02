import java.util.ArrayList;
import java.util.List;

/**
 * Day 021 — executing a parsed script against an interval scheduler.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Execution walks the
 * operations in order, collecting the lines output-producing commands print.
 * A runtime failure raises {@link ScriptException} at the position of the
 * failing command, and no partial output is returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Runs {@code ops} on a fresh scheduler and returns outputs and statistics. */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        IntervalScheduler scheduler = new IntervalScheduler();
        List<String> lines = new ArrayList<>();
        long operations = 0;
        int peakIntervals = 0;

        for (Op op : ops) {
            String kind = op.kind();
            try {
                switch (kind) {
                    case "add" -> scheduler.add(op.name(), op.start(), op.end(), op.weight());
                    case "remove" -> scheduler.remove(op.name());
                    case "schedule" -> lines.add(scheduler.schedule());
                    case "weighted" -> lines.add(scheduler.weighted());
                    case "merge" -> lines.addAll(scheduler.merge());
                    case "dump" -> lines.addAll(scheduler.dumpLines());
                    case "clear" -> scheduler.clear();
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + kind + "'.");
                }
            } catch (SchedulerException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }
            operations++;
            if (scheduler.intervalCount() > peakIntervals) {
                peakIntervals = scheduler.intervalCount();
            }
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(operations, scheduler.adds(), scheduler.removes(),
                scheduler.sorts(), scheduler.comparisons(), scheduler.schedules(),
                scheduler.weighteds(), scheduler.merges(), scheduler.intervalCount(),
                peakIntervals, scheduler.lastScheduleCount(), scheduler.lastWeightedValue(),
                output.toString());
    }
}
