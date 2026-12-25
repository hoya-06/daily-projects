/**
 * Day 13 — an operation cannot be carried out on the graph: a missing vertex
 * or edge, a duplicate vertex, a self-loop, an unreachable target or a weight
 * sum overflow. The engine turns this into a {@link ScriptException} at the
 * position of the operation that failed.
 */
public final class GraphException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    GraphException(String message) {
        super(message);
    }
}
