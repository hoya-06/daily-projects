/**
 * Day 14 — an operation cannot be carried out on the disjoint-set union: a
 * duplicate vertex, a missing vertex, a self-loop or a total weight overflow.
 * The engine turns this into a {@link ScriptException} at the position of the
 * operation that failed.
 */
public final class DsuException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    DsuException(String message) {
        super(message);
    }
}
