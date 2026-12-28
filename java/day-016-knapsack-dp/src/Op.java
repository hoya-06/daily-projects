import java.util.List;

/**
 * Day 16 — one parsed operation and the position of its command.
 *
 * @param kind     command name, e.g. {@code add} or {@code solve}
 * @param line     1-based line number in the script
 * @param column   1-based column of the command, in code points
 * @param args     item-name arguments in order ({@code add} keeps its name,
 *                 {@code remove} its name, the rest none)
 * @param weight   the parsed weight of an {@code add} command, else 0
 * @param value    the parsed value of an {@code add} command, else 0
 * @param capacity the parsed capacity of a {@code solve} or {@code table}
 *                 command, else 0
 */
public record Op(String kind, int line, int column, List<String> args, long weight,
        long value, int capacity) {

    /** An operation with no arguments. */
    public static Op plain(String kind, int line, int column) {
        return new Op(kind, line, column, List.of(), 0L, 0L, 0);
    }

    /** An operation whose argument is an item name ({@code remove}). */
    public static Op named(String kind, int line, int column, String name) {
        return new Op(kind, line, column, List.of(name), 0L, 0L, 0);
    }

    /** An {@code add} operation with its name, weight and value. */
    public static Op add(int line, int column, String name, long weight, long value) {
        return new Op("add", line, column, List.of(name), weight, value, 0);
    }

    /** A {@code solve} or {@code table} operation with its capacity. */
    public static Op capacity(String kind, int line, int column, int capacity) {
        return new Op(kind, line, column, List.of(), 0L, 0L, capacity);
    }
}
