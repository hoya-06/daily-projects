/**
 * Day 20 — one parsed operation and the position of its command.
 *
 * @param kind    command name, e.g. {@code set} or {@code solve}
 * @param line    1-based line number in the script
 * @param column  1-based column of the command, in code points
 * @param number  validated LIMIT of {@code count} (default 1000 when omitted);
 *                else 0
 * @param row     validated 0-based row of {@code set}, {@code unset} or
 *                {@code candidates}; else 0
 * @param col     validated 0-based column of {@code set}, {@code unset} or
 *                {@code candidates}; else 0
 * @param value   validated digit 1..9 of {@code set}; else 0
 * @param puzzle  the 81 parsed digits of {@code puzzle} (0 = empty); else null
 */
public record Op(String kind, int line, int column, int number, int row, int col,
        int value, int[] puzzle) {

    /** An operation with no arguments ({@code solve}, {@code dump}, ...). */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, 0, 0, 0, 0, null);
    }

    /** A {@code count} operation with its validated LIMIT. */
    public static Op number(String kind, int line, int column, int number) {
        return new Op(kind, line, column, number, 0, 0, 0, null);
    }

    /** An {@code unset} or {@code candidates} operation with its cell. */
    public static Op cell(String kind, int line, int column, int row, int col) {
        return new Op(kind, line, column, 0, row, col, 0, null);
    }

    /** A {@code set} operation with its cell and validated digit. */
    public static Op set(String kind, int line, int column, int row, int col, int value) {
        return new Op(kind, line, column, 0, row, col, value, null);
    }

    /** A {@code puzzle} operation with its 81 parsed digits. */
    public static Op puzzle(String kind, int line, int column, int[] digits) {
        return new Op(kind, line, column, 0, 0, 0, 0, digits);
    }
}
