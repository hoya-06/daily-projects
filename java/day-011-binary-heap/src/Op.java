import java.util.List;

/**
 * Day 11 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code push}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param key    first argument (key or {@code contains}/{@code delete} key), else {@code null}
 * @param value  second argument (push value), else {@code null}
 * @param pairs  {@code build} entries in listed order (empty for other commands)
 */
public record Op(String kind, int line, int column, String key, String value, List<Pair> pairs) {

    /** An operation with no argument. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, null, null, List.of());
    }

    /** An operation with one argument. */
    public static Op withKey(String kind, int line, int column, String key) {
        return new Op(kind, line, column, key, null, List.of());
    }

    /** An operation with two arguments (push). */
    public static Op withPair(String kind, int line, int column, String key, String value) {
        return new Op(kind, line, column, key, value, List.of());
    }

    /** A build operation with its listed entries. */
    public static Op build(int line, int column, List<Pair> pairs) {
        return new Op("build", line, column, null, null, List.copyOf(pairs));
    }
}
