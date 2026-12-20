/**
 * Day 8 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code push_back}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param value  argument of a push command, otherwise {@code null}
 * @param index  argument of {@code get}, otherwise {@code null}
 */
public record Op(String kind, int line, int column, String value, Integer index) {

    /** An operation with no argument. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, null, null);
    }

    /** A push operation with a value argument. */
    public static Op withValue(String kind, int line, int column, String value) {
        return new Op(kind, line, column, value, null);
    }

    /** A get operation with an index argument. */
    public static Op withIndex(String kind, int line, int column, int index) {
        return new Op(kind, line, column, null, index);
    }
}
