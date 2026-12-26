import java.util.List;

/**
 * Day 14 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code union} or {@code edge}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param args   vertex arguments in order ({@code edge} keeps only its two
 *               endpoint names; the weight lives in {@code weight})
 * @param weight the parsed weight of an {@code edge} command, else 0
 */
public record Op(String kind, int line, int column, List<String> args, long weight) {

    /** An operation with no arguments. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, List.of(), 0L);
    }

    /** An operation whose arguments are vertex names. */
    public static Op withArgs(String kind, int line, int column, List<String> args) {
        return new Op(kind, line, column, List.copyOf(args), 0L);
    }

    /** An {@code edge} operation with its two endpoints and weight. */
    public static Op edge(int line, int column, String from, String to, long weight) {
        return new Op("edge", line, column, List.of(from, to), weight);
    }
}
