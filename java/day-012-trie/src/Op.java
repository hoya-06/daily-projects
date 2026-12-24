import java.util.List;

/**
 * Day 12 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code insert}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param word   the single argument of a unary command, else {@code null}
 * @param words  the words of a {@code build} command in order (empty otherwise)
 */
public record Op(String kind, int line, int column, String word, List<String> words) {

    /** An operation with no argument. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, null, List.of());
    }

    /** An operation with one argument. */
    public static Op withWord(String kind, int line, int column, String word) {
        return new Op(kind, line, column, word, List.of());
    }

    /** A build operation with its words in order. */
    public static Op build(int line, int column, List<String> words) {
        return new Op("build", line, column, null, List.copyOf(words));
    }
}
