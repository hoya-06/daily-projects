import java.util.ArrayList;
import java.util.List;

/**
 * Day 7 — line-level LCS comparison that builds the edit script.
 *
 * <p>{@code dp[i][j]} is the length of the longest common subsequence of
 * {@code old[i:]} and {@code new[j:]}. Walking forward from {@code (0, 0)}
 * yields a shortest edit script. When a deletion and an insertion are both
 * optimal the walk prefers the deletion, matching the Python and C versions
 * and GNU diff's {@code -old} / {@code +new} order for a replaced line.
 *
 * <p>Common prefix and suffix lines are matched before the table is built:
 * they belong to every optimal alignment, and trimming them keeps the table
 * small. The table has a fixed upper bound, reported as an input error
 * instead of quietly eating all memory.
 */
public final class LcsDiff {

    /** Upper bound on the LCS table size, in cells (16 million ints = 64 MB). */
    public static final long MAX_DP_CELLS = 16_000_000L;

    private LcsDiff() {
        // utility class
    }

    /** Returns the LCS length of two line lists; a small helper for callers. */
    public static int lcsLength(List<Line> old, List<Line> newLines) throws InputException {
        int oldCount = old.size();
        int newCount = newLines.size();
        if (oldCount == 0 || newCount == 0) {
            return 0;
        }
        int width = newCount + 1;
        long cells = ((long) oldCount + 1) * (long) width;
        if (cells > MAX_DP_CELLS) {
            throw new InputException(tooLarge(cells));
        }
        Line[] oldArr = old.toArray(new Line[0]);
        Line[] newArr = newLines.toArray(new Line[0]);
        int[] dp = new int[(int) cells];
        for (int i = oldCount - 1; i >= 0; i--) {
            int base = i * width;
            int nextBase = base + width;
            Line oldLine = oldArr[i];
            for (int j = newCount - 1; j >= 0; j--) {
                if (oldLine.equals(newArr[j])) {
                    dp[base + j] = dp[nextBase + j + 1] + 1;
                } else {
                    int down = dp[nextBase + j];
                    int right = dp[base + j + 1];
                    dp[base + j] = down >= right ? down : right;
                }
            }
        }
        return dp[0];
    }

    /** Builds the minimal edit script turning {@code old} into {@code newLines}. */
    public static List<Op> buildScript(List<Line> old, List<Line> newLines)
            throws InputException {
        int oldCount = old.size();
        int newCount = newLines.size();

        Line[] oldArr = old.toArray(new Line[0]);
        Line[] newArr = newLines.toArray(new Line[0]);

        int prefix = 0;
        int limit = Math.min(oldCount, newCount);
        while (prefix < limit && oldArr[prefix].equals(newArr[prefix])) {
            prefix++;
        }

        int suffix = 0;
        while (suffix < oldCount - prefix
                && suffix < newCount - prefix
                && oldArr[oldCount - 1 - suffix].equals(newArr[newCount - 1 - suffix])) {
            suffix++;
        }

        int midOld = oldCount - prefix - suffix;
        int midNew = newCount - prefix - suffix;
        int width = midNew + 1;
        long cells = ((long) midOld + 1) * (long) width;
        if (cells > MAX_DP_CELLS) {
            throw new InputException(tooLarge(cells));
        }
        int[] dp = new int[(int) cells];
        for (int i = midOld - 1; i >= 0; i--) {
            int base = i * width;
            int nextBase = base + width;
            Line oldLine = oldArr[prefix + i];
            for (int j = midNew - 1; j >= 0; j--) {
                if (oldLine.equals(newArr[prefix + j])) {
                    dp[base + j] = dp[nextBase + j + 1] + 1;
                } else {
                    int down = dp[nextBase + j];
                    int right = dp[base + j + 1];
                    dp[base + j] = down >= right ? down : right;
                }
            }
        }

        List<Op> ops = new ArrayList<>(oldCount + newCount);
        for (int index = 0; index < prefix; index++) {
            ops.add(new Op(Op.EQUAL, oldArr[index]));
        }

        int i = 0;
        int j = 0;
        while (i < midOld && j < midNew) {
            if (oldArr[prefix + i].equals(newArr[prefix + j])) {
                ops.add(new Op(Op.EQUAL, oldArr[prefix + i]));
                i++;
                j++;
            } else if (dp[(i + 1) * width + j] >= dp[i * width + j + 1]) {
                ops.add(new Op(Op.DELETE, oldArr[prefix + i]));
                i++;
            } else {
                ops.add(new Op(Op.INSERT, newArr[prefix + j]));
                j++;
            }
        }
        while (i < midOld) {
            ops.add(new Op(Op.DELETE, oldArr[prefix + i]));
            i++;
        }
        while (j < midNew) {
            ops.add(new Op(Op.INSERT, newArr[prefix + j]));
            j++;
        }
        for (int offset = 0; offset < suffix; offset++) {
            ops.add(new Op(Op.EQUAL, oldArr[oldCount - suffix + offset]));
        }
        return ops;
    }

    private static String tooLarge(long cells) {
        return "comparison needs an LCS table of " + cells
                + " cells (limit " + MAX_DP_CELLS + ").";
    }
}
