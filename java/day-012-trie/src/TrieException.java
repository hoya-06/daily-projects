/**
 * Day 12 — an operation cannot be carried out on the trie: a missing word or
 * text with no stored prefix. The engine turns this into a
 * {@link ScriptException} at the position of the operation that failed.
 */
public final class TrieException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    TrieException(String message) {
        super(message);
    }
}
