/** Day 18 — a script line is malformed or an operation failed at runtime. */
public final class ScriptException extends Exception {
    private static final long serialVersionUID = 1L;

    private final int line;
    private final int column;
    private final String message;

    public ScriptException(int line, int column, String message) {
        super(message);
        this.line = line;
        this.column = column;
        this.message = message;
    }

    public int line() {
        return line;
    }

    public int column() {
        return column;
    }

    @Override
    public String getMessage() {
        return message;
    }
}
