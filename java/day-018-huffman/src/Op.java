import java.util.List;

/**
 * Day 18 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code text} or {@code build}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param args   the optional string argument of {@code text} / {@code encode} /
 *               {@code decode} when present, otherwise an empty list
 * @param symbol the code point of a {@code freq} command, else -1
 * @param freq   the validated frequency of a {@code freq} command, else 0
 */
public record Op(String kind, int line, int column, List<String> args, int symbol, long freq) {

    /** An operation with no arguments ({@code build}, {@code clear}, ...). */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, List.of(), -1, 0L);
    }

    /** A {@code text}, {@code encode} or {@code decode} operation with its token. */
    public static Op optional(String kind, int line, int column, String token) {
        return new Op(kind, line, column, List.of(token), -1, 0L);
    }

    /** A {@code freq} operation with its validated symbol and frequency. */
    public static Op freq(int line, int column, int symbol, long frequency) {
        return new Op("freq", line, column, List.of(), symbol, frequency);
    }
}
