import java.util.ArrayList;
import java.util.List;

/**
 * Day 7 — grouping an edit script into unified-diff hunks and counting
 * changes.
 *
 * <p>Every change gets {@code context} unchanged lines on each side. Windows
 * that overlap or touch (at most {@code 2 * context} unchanged lines between
 * two changes) merge into one hunk, as GNU diff does. When a count is 0 the
 * start is the number of lines consumed before the hunk; both counts are
 * always printed.
 */
public final class DiffAnalyzer {

    private DiffAnalyzer() {
        // utility class
    }

    /** Counts the script's operations and groups its changes into hunks. */
    public static DiffSummary buildSummary(TextFile old, TextFile newFile,
            List<Op> ops, int context) {
        int added = 0;
        int removed = 0;
        int unchanged = 0;
        for (Op op : ops) {
            if (op.kind() == Op.INSERT) {
                added++;
            } else if (op.kind() == Op.DELETE) {
                removed++;
            } else {
                unchanged++;
            }
        }

        List<int[]> ranges = hunkRanges(ops, context);
        List<Hunk> hunks = new ArrayList<>();
        int oldBefore = 0;
        int newBefore = 0;
        int position = 0;
        for (int[] range : ranges) {
            int start = range[0];
            int end = range[1];
            while (position < start) {
                if (ops.get(position).kind() != Op.INSERT) {
                    oldBefore++;
                }
                if (ops.get(position).kind() != Op.DELETE) {
                    newBefore++;
                }
                position++;
            }

            int oldCount = 0;
            int newCount = 0;
            int hunkAdded = 0;
            int hunkRemoved = 0;
            for (int index = start; index < end; index++) {
                char kind = ops.get(index).kind();
                if (kind == Op.EQUAL) {
                    oldCount++;
                    newCount++;
                } else if (kind == Op.DELETE) {
                    oldCount++;
                    hunkRemoved++;
                } else {
                    newCount++;
                    hunkAdded++;
                }
            }

            int oldStart = oldCount > 0 ? oldBefore + 1 : oldBefore;
            int newStart = newCount > 0 ? newBefore + 1 : newBefore;
            hunks.add(new Hunk(oldStart, oldCount, newStart, newCount,
                    hunkAdded, hunkRemoved, start, end));
            oldBefore += oldCount;
            newBefore += newCount;
            position = end;
        }

        return new DiffSummary(
                old.name(),
                newFile.name(),
                added == 0 && removed == 0,
                context,
                old.lines().size(),
                newFile.lines().size(),
                added,
                removed,
                unchanged,
                hunks);
    }

    private static List<int[]> hunkRanges(List<Op> ops, int context) {
        List<int[]> ranges = new ArrayList<>();
        int length = ops.size();
        int first = -1;
        for (int index = 0; index < length; index++) {
            if (ops.get(index).kind() != Op.EQUAL) {
                first = index;
                break;
            }
        }
        if (first < 0) {
            return ranges;
        }

        int start = Math.max(0, first - context);
        int end = Math.min(length, first + context + 1);
        for (int index = first + 1; index < length; index++) {
            if (ops.get(index).kind() == Op.EQUAL) {
                continue;
            }
            int nextStart = Math.max(0, index - context);
            int nextEnd = Math.min(length, index + context + 1);
            if (nextStart <= end) {
                if (nextEnd > end) {
                    end = nextEnd;
                }
            } else {
                ranges.add(new int[] {start, end});
                start = nextStart;
                end = nextEnd;
            }
        }
        ranges.add(new int[] {start, end});
        return ranges;
    }
}
