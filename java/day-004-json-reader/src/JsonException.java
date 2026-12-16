/**
 * Day 4 — a document that breaks the JSON grammar.
 *
 * <p>Every message is the message the Python and C versions produce for the
 * same input, and every one names the line and column where parsing stopped:
 * {@code line 1, column 8: trailing comma in an object is not allowed.}
 */
public final class JsonException extends Exception {

    private static final long serialVersionUID = 1L;

    public JsonException(String message) {
        super(message);
    }

    /** An error at a position, counted from 1 in code points. */
    public static JsonException at(int line, int column, String message) {
        return new JsonException("line " + line + ", column " + column + ": " + message);
    }
}
