/**
 * Day 021 — the script cannot be read or is not valid UTF-8 (exit status 3).
 */
public final class InputException extends Exception {
    private static final long serialVersionUID = 1L;

    public InputException(String message) {
        super(message);
    }
}
