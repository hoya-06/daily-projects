/**
 * Day 15 — an operation cannot be carried out on the DAG: a duplicate
 * vertex, a missing vertex, a self-loop, a cycle or an earliest time
 * overflow. The engine turns this into a {@link ScriptException} at the
 * position of the operation that failed.
 */
public final class DagException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    DagException(String message) {
        super(message);
    }
}
