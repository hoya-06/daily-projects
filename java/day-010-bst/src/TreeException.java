/**
 * Day 10 — an operation cannot be carried out on the tree: a missing key, an
 * empty tree, or no predecessor or successor. The engine turns this into a
 * {@link ScriptException} at the position of the operation that failed.
 */
public final class TreeException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    TreeException(String message) {
        super(message);
    }
}
