/**
 * Day 7 — one step of the edit script: its kind and the line it carries.
 *
 * <p>{@link #EQUAL} lines are in both files, {@link #DELETE} lines only in
 * the old file and {@link #INSERT} lines only in the new one.
 */
public record Op(char kind, Line line) {

    public static final char EQUAL = ' ';
    public static final char DELETE = '-';
    public static final char INSERT = '+';
}
