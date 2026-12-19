/**
 * Day 7 — one unified-diff hunk: header numbers, counts and script range.
 */
public record Hunk(
        int oldStart,
        int oldCount,
        int newStart,
        int newCount,
        int added,
        int removed,
        int rangeStart,
        int rangeEnd) {

    /** The {@code @@ -a,b +c,d @@} header line. */
    public String header() {
        return "@@ -" + oldStart + "," + oldCount
                + " +" + newStart + "," + newCount + " @@";
    }
}
