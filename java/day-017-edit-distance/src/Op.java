import java.util.List;

/**
 * Day 17 — one parsed operation and the position of its command.
 *
 * @param kind     command name, e.g. {@code setA} or {@code distance}
 * @param line     1-based line number in the script
 * @param column   1-based column of the command, in code points
 * @param args     the single sequence argument of {@code setA} / {@code setB}
 *                 when present, otherwise an empty list
 * @param ins      insertion cost of a {@code costs} command, else 0
 * @param dele     deletion cost of a {@code costs} command, else 0
 * @param sub      substitution cost of a {@code costs} command, else 0
 */
public record Op(String kind, int line, int column, List<String> args, long ins, long dele,
        long sub) {

    /** An operation with no arguments ({@code distance}, {@code clearA}, ...). */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, List.of(), 0L, 0L, 0L);
    }

    /** A {@code setA} or {@code setB} operation with a sequence token. */
    public static Op sequence(String kind, int line, int column, String text) {
        return new Op(kind, line, column, List.of(text), 0L, 0L, 0L);
    }

    /** A {@code costs} operation with its three validated costs. */
    public static Op costs(int line, int column, long ins, long dele, long sub) {
        return new Op("costs", line, column, List.of(), ins, dele, sub);
    }
}
