/**
 * Day 3 — a document that breaks the CSV grammar or the header rules.
 *
 * <p>Every message is the message the Python and C versions produce for the
 * same input, and a positional one names the line and the column where parsing
 * stopped: {@code line 2, column 6: unexpected character after closing quote.}
 */
public final class CsvException extends Exception {

    private static final long serialVersionUID = 1L;

    public CsvException(String message) {
        super(message);
    }

    /** An error at a position, counted from 1 in code points. */
    public static CsvException at(int line, int column, String message) {
        return new CsvException("line " + line + ", column " + column + ": " + message);
    }
}
