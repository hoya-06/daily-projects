import java.util.ArrayList;
import java.util.List;

/**
 * Day 3 — a parsed document: the header record and the records under it.
 *
 * <p>The lists are copied on the way in, so a table cannot be changed after the
 * parser has handed it out; a report is a function of values that hold still.
 */
public record Table(List<String> header, List<List<String>> rows) {

    public Table {
        header = List.copyOf(header);
        List<List<String>> copy = new ArrayList<>(rows.size());
        for (List<String> row : rows) {
            copy.add(List.copyOf(row));
        }
        rows = List.copyOf(copy);
    }

    /** How many columns the header declares. */
    public int width() {
        return header.size();
    }
}
