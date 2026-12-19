/**
 * Day 7 — an input could not be read, was not valid UTF-8, or is too large
 * to compare. This maps to exit status 3.
 */
public final class InputException extends Exception {

    private static final long serialVersionUID = 1L;

    public InputException(String message) {
        super(message);
    }
}
