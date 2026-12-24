/**
 * Day 12 — a script line is malformed or an operation failed at runtime
 * (exit status 2). The position is 1-based, with the column in code points.
 */
public final class ScriptException extends Exception {
    private static final long serialVersionUID = 1L;

    private final int line;
    private final int column;

    ScriptException(int line, int column, String message) {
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
}
