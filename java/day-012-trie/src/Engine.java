import java.util.ArrayList;
import java.util.List;

/**
 * Day 12 — executing a parsed script against a trie.
 *
 * <p>The whole script is parsed before a single operation runs, so a syntax
 * error anywhere wins over an earlier runtime failure. Operations run in
 * order and output-producing commands collect one line each. A runtime
 * failure (missing word, no prefix match) throws {@link ScriptException} at
 * the position of the failing command; the partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats words as {@code [w1, w2]} ({@code []} when empty). */
    public static String formatWords(List<String> words) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < words.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(words.get(index));
        }
        return out.append(']').toString();
    }

    /**
     * Runs {@code ops} on a fresh trie and returns its outputs and statistics.
     *
     * @throws ScriptException when an operation fails at runtime
     */
    public static RunResult execute(List<Op> ops) throws ScriptException {
        Trie trie = new Trie();
        List<String> lines = new ArrayList<>();
        int operations = 0;
        int peakSize = 0;
        int peakNodes = 1; // the root exists from the start

        for (Op op : ops) {
            String word = op.word() == null ? "" : op.word();
            try {
                switch (op.kind()) {
                    case "insert" -> trie.insert(word);
                    case "contains" -> lines.add(trie.contains(word) ? "true" : "false");
                    case "startsWith" -> lines.add(trie.startsWith(word) ? "true" : "false");
                    case "count" -> lines.add(Integer.toString(trie.count(word)));
                    case "delete" -> trie.delete(word);
                    case "keys" -> lines.add(formatWords(trie.keys(word)));
                    case "longestPrefix" -> lines.add(trie.longestPrefix(word));
                    case "build" -> trie.build(op.words());
                    case "size" -> lines.add(Integer.toString(trie.size()));
                    case "nodes" -> lines.add(Integer.toString(trie.nodes()));
                    case "height" -> lines.add(Integer.toString(trie.height()));
                    case "empty" -> lines.add(trie.size() == 0 ? "true" : "false");
                    case "clear" -> trie.clear();
                    case "dump" -> lines.addAll(trie.dumpLines());
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + op.kind() + "'.");
                }
            } catch (TrieException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }

            operations++;
            if (trie.size() > peakSize) {
                peakSize = trie.size();
            }
            if (trie.nodes() > peakNodes) {
                peakNodes = trie.nodes();
            }
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        return new RunResult(trie.size(), peakSize, trie.nodes(), peakNodes, trie.height(),
                operations, trie.inserts(), trie.duplicates(), trie.deletes(), trie.prunedNodes(),
                trie.lookups(), trie.builds(), trie.charsVisited(), trie.allWords(),
                output.toString());
    }
}
