/**
 * Day 6 — a syntax or evaluation error at a position in the expression source.
 *
 * <p>The position is a line and a column counted in Unicode code points, so
 * the Java, Python and C versions report the same place for the same input.
 */
public final class ExpressionException extends Exception {

    private static final long serialVersionUID = 1L;

    private final int line;
    private final int column;

    public ExpressionException(int line, int column, String message) {
        super(message);
        this.line = line;
        this.column = column;
    }

    public int line() {
        return line;
    }

    public int column() {
        return column;
    }

    /** The complete message, naming the source and the position. */
    public String describe(String source) {
        return source + ": line " + line + ", column " + column + ": " + getMessage();
    }
}
