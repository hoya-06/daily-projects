/**
 * Day 9 — an operation cannot be carried out on the hash table: a missing
 * key or the maximum capacity. The engine turns this into a
 * {@link ScriptException} at the position of the operation that failed.
 */
public final class TableException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    TableException(String message) {
        super(message);
    }
}
