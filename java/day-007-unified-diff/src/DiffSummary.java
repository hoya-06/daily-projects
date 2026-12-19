import java.util.List;

/**
 * Day 7 — everything the text, stats and JSON reports need about one
 * comparison.
 */
public record DiffSummary(
        String oldName,
        String newName,
        boolean identical,
        int context,
        int oldLines,
        int newLines,
        int added,
        int removed,
        int unchanged,
        List<Hunk> hunks) {
}
