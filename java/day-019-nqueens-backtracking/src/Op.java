/**
 * Day 19 — one parsed operation and the position of its command.
 *
 * @param kind   command name, e.g. {@code size} or {@code solve}
 * @param line   1-based line number in the script
 * @param column 1-based column of the command, in code points
 * @param number validated board size of {@code size}, or validated LIMIT of
 *               {@code list} (default 10 when omitted); else 0
 * @param row    validated row of {@code place} / {@code remove}; else 0
 * @param col    validated column of {@code place} / {@code remove}; else 0
 */
public record Op(String kind, int line, int column, int number, int row, int col) {

    /** An operation with no arguments ({@code solve}, {@code count}, ...). */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, 0, 0, 0);
    }

    /** A {@code size} operation with its validated board size. */
    public static Op number(String kind, int line, int column, int number) {
        return new Op(kind, line, column, number, 0, 0);
    }

    /** A {@code place} or {@code remove} operation with its validated indices. */
    public static Op position(String kind, int line, int column, int row, int col) {
        return new Op(kind, line, column, 0, row, col);
    }
}
