/**
 * Day 8 — an operation cannot be carried out on the deque: underflow, the
 * capacity limit or an out-of-range index. The engine turns this into a
 * {@link ScriptException} at the position of the operation that failed.
 */
public final class DequeException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    DequeException(String message) {
        super(message);
    }
}
