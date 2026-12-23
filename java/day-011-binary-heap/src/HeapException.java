/**
 * Day 11 — an operation cannot be carried out on the heap: an empty heap or a
 * missing key. The engine turns this into a {@link ScriptException} at the
 * position of the operation that failed.
 */
public final class HeapException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    HeapException(String message) {
        super(message);
    }
}
