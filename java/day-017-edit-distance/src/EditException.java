/**
 * Day 17 — an operation cannot be carried out by the edit-distance solver: a
 * DP table over the 4,000,000-cell cap or a printed table over the 2000-cell
 * limit. The engine turns this into a {@link ScriptException} at the position
 * of the operation that failed.
 */
public final class EditException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    EditException(String message) {
        super(message);
    }
}
