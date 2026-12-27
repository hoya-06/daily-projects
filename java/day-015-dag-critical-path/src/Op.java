import java.util.List;

/**
 * Day 15 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code addVertex} or {@code addEdge}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param args   vertex arguments in order ({@code addEdge} keeps only its two
 *               endpoint names; the weight lives in {@code weight})
 * @param weight the parsed weight of an {@code addEdge} command, else 0
 */
public record Op(String kind, int line, int column, List<String> args, long weight) {

    /** An operation with no arguments. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, List.of(), 0L);
    }

    /** An operation whose argument is a vertex name. */
    public static Op vertex(String kind, int line, int column, String name) {
        return new Op(kind, line, column, List.of(name), 0L);
    }

    /** An {@code addEdge} operation with its two endpoints and weight. */
    public static Op addEdge(int line, int column, String from, String to, long weight) {
        return new Op("addEdge", line, column, List.of(from, to), weight);
    }
}
