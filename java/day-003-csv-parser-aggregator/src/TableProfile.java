import java.util.List;

/** Day 3 — every column of one document, with the source it came from. */
public record TableProfile(
        String source,
        String delimiter,
        long rows,
        boolean includeStats,
        List<ColumnProfile> columns) {

    public TableProfile {
        columns = List.copyOf(columns);
    }
}
