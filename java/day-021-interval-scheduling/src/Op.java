/**
 * Day 021 — one parsed operation and the position of its command.
 *
 * @param kind    command name, e.g. {@code add} or {@code schedule}
 * @param line    1-based line number in the script
 * @param column  1-based column of the command, in code points
 * @param name    interval name of {@code add} and {@code remove}; else null
 * @param start   validated START of {@code add}; else 0
 * @param end     validated END of {@code add}; else 0
 * @param weight  validated WEIGHT of {@code add} (default 1); else 0
 */
public record Op(String kind, int line, int column, String name, long start, long end,
        long weight) {

    /** An operation with no arguments ({@code schedule}, {@code dump}, ...). */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, null, 0, 0, 0);
    }

    /** A {@code remove} operation with its interval name. */
    public static Op named(String kind, int line, int column, String name) {
        return new Op(kind, line, column, name, 0, 0, 0);
    }

    /** An {@code add} operation with its name, endpoints and weight. */
    public static Op interval(String kind, int line, int column, String name, long start,
            long end, long weight) {
        return new Op(kind, line, column, name, start, end, weight);
    }
}
