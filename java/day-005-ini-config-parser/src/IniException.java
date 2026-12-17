/**
 * Day 5 — a file that breaks the INI grammar.
 *
 * <p>The message starts with the file it came from and the position on it:
 * {@code config.ini: line 3, column 5: ...}. The line counts {@code \r\n}, bare
 * {@code \r} or {@code \n}, and the column counts Unicode code points from the
 * start of the line, so the position is the one a text editor would show.
 */
public final class IniException extends Exception {

    private static final long serialVersionUID = 1L;

    private IniException(String message) {
        super(message);
    }

    /** Builds an error naming the file and the position where parsing stopped. */
    public static IniException at(String source, int line, int column, String message) {
        return new IniException(source + ": line " + line + ", column " + column + ": " + message);
    }
}
