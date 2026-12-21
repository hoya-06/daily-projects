/**
 * Day 9 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code put}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param key    key argument (for put, get, delete, has, hash), otherwise {@code null}
 * @param value  value argument of {@code put}, otherwise {@code null}
 */
public record Op(String kind, int line, int column, String key, String value) {

    /** An operation with no argument. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, null, null);
    }

    /** An operation with one key argument. */
    public static Op withKey(String kind, int line, int column, String key) {
        return new Op(kind, line, column, key, null);
    }

    /** A put operation with a key and a value. */
    public static Op withPair(String kind, int line, int column, String key, String value) {
        return new Op(kind, line, column, key, value);
    }
}
