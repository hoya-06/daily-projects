/**
 * Day 16 — an operation cannot be carried out by the knapsack solver: a
 * duplicate item, a missing item, a DP table over the cell cap, a printed
 * table over its output limit or a value overflow. The engine turns this
 * into a {@link ScriptException} at the position of the operation that failed.
 */
public final class KnapException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    KnapException(String message) {
        super(message);
    }
}
