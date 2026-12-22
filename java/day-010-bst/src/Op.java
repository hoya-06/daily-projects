/**
 * Day 10 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code insert}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param key    first argument (key, key prefix, traversal order or range low), else {@code null}
 * @param value  second argument (insert value or range high), else {@code null}
 */
public record Op(String kind, int line, int column, String key, String value) {

    /** An operation with no argument. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, null, null);
    }

    /** An operation with one argument. */
    public static Op withKey(String kind, int line, int column, String key) {
        return new Op(kind, line, column, key, null);
    }

    /** An operation with two arguments (insert, between). */
    public static Op withPair(String kind, int line, int column, String key, String value) {
        return new Op(kind, line, column, key, value);
    }
}
