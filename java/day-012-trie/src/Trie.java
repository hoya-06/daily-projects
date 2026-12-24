import java.util.ArrayList;
import java.util.List;

/**
 * Day 12 — a character trie (prefix tree) built from scratch over Unicode
 * code points.
 *
 * <p>Every node holds its children as a list of {@code (codePoint, child)}
 * edges kept sorted ascending by code point. There is no {@code HashMap}
 * anywhere: finding a child scans that small sorted list, inserting a new
 * edge splices it in place, and every traversal ({@code keys}, {@code dump},
 * {@code words}) walks the children in code-point order — so Python, Java
 * and C see the same tree shape, the same ordering and the same counters.
 *
 * <p>The root always exists and counts as one node: an empty trie has
 * {@code nodes == 1} and {@code height == 0}. Words are never empty (a word
 * is a single non-blank script token), so the root is never the end of a
 * word.
 *
 * <p>Counter rules (identical in all three languages):
 * <ul>
 *   <li>{@code inserts} — every word insertion attempt, from {@code insert}
 *       and from each word of {@code build}; {@code duplicates} — attempts
 *       where the word was already stored.</li>
 *   <li>{@code deletes} — successful {@code delete} commands;
 *       {@code prunedNodes} — nodes removed by bottom-up pruning after a
 *       delete (never counted for {@code clear} or the clear inside
 *       {@code build}).</li>
 *   <li>{@code lookups} — one per {@code contains}, {@code startsWith},
 *       {@code count}, {@code keys} or {@code longestPrefix} command.</li>
 *   <li>{@code charsVisited} — one per code point examined while walking down
 *       from the root for {@code insert}, {@code contains}, {@code startsWith},
 *       {@code count}, {@code delete}, {@code keys}, {@code longestPrefix} and
 *       each word of {@code build}. A walk that fails at a character counts
 *       that character too. Walking subtrees to enumerate {@code keys},
 *       {@code dump}, {@code height} or the stats {@code words} costs
 *       nothing.</li>
 *   <li>{@code builds} — one per {@code build} command; {@code build} clears
 *       the trie and then inserts its words in order, so its attempts,
 *       duplicates and character steps count exactly like {@code insert}.</li>
 * </ul>
 */
public final class Trie {

    /** One child edge: a Unicode code point and the child node. */
    static final class Edge {
        private final int codePoint;
        private final Node child;

        Edge(int codePoint, Node child) {
            this.codePoint = codePoint;
            this.child = child;
        }

        int codePoint() {
            return codePoint;
        }

        Node child() {
            return child;
        }
    }

    /** One trie node: sorted child edges, a word-end flag and a subtree count. */
    static final class Node {
        private final List<Edge> edges = new ArrayList<>();
        private boolean terminal;
        private int wordCount;
    }

    private Node root = new Node();
    private int size;
    private int nodes = 1; // live nodes, including the root
    private long inserts;
    private long duplicates;
    private long deletes;
    private long prunedNodes;
    private long lookups;
    private long builds;
    private long charsVisited;

    public int size() {
        return size;
    }

    /** Live node count, including the root. */
    public int nodes() {
        return nodes;
    }

    public long inserts() {
        return inserts;
    }

    public long duplicates() {
        return duplicates;
    }

    public long deletes() {
        return deletes;
    }

    public long prunedNodes() {
        return prunedNodes;
    }

    public long lookups() {
        return lookups;
    }

    public long builds() {
        return builds;
    }

    public long charsVisited() {
        return charsVisited;
    }

    /** Package-private root accessor for the test harness. */
    Node root() {
        return root;
    }

    /**
     * Returns the index of the first edge whose code point is not below
     * {@code codePoint}: either the matching edge's index or the position
     * where a new edge belongs, keeping the list sorted.
     */
    private static int findEdge(Node node, int codePoint) {
        List<Edge> edges = node.edges;
        int index = 0;
        while (index < edges.size() && edges.get(index).codePoint() < codePoint) {
            index++;
        }
        return index;
    }

    private static boolean edgeMatches(Node node, int index, int codePoint) {
        return index < node.edges.size() && node.edges.get(index).codePoint() == codePoint;
    }

    /** Follows {@code text} from the root, counting one step per code point. */
    private Node walk(String text) {
        Node node = root;
        int index = 0;
        while (index < text.length()) {
            int codePoint = text.codePointAt(index);
            index += Character.charCount(codePoint);
            charsVisited++;
            int edgeIndex = findEdge(node, codePoint);
            if (!edgeMatches(node, edgeIndex, codePoint)) {
                return null;
            }
            node = node.edges.get(edgeIndex).child();
        }
        return node;
    }

    /** Inserts {@code word}; a word already stored counts as a duplicate. */
    public void insert(String word) {
        inserts++;
        Node node = root;
        int index = 0;
        while (index < word.length()) {
            int codePoint = word.codePointAt(index);
            index += Character.charCount(codePoint);
            charsVisited++;
            int edgeIndex = findEdge(node, codePoint);
            if (edgeMatches(node, edgeIndex, codePoint)) {
                node = node.edges.get(edgeIndex).child();
            } else {
                Node child = new Node();
                node.edges.add(edgeIndex, new Edge(codePoint, child));
                nodes++;
                node = child;
            }
        }

        if (node.terminal) {
            duplicates++;
            return;
        }

        node.terminal = true;
        size++;
        // Refresh subtree word counts along the path (root first).
        Node walkNode = root;
        walkNode.wordCount++;
        index = 0;
        while (index < word.length()) {
            int codePoint = word.codePointAt(index);
            index += Character.charCount(codePoint);
            int edgeIndex = findEdge(walkNode, codePoint);
            walkNode = walkNode.edges.get(edgeIndex).child();
            walkNode.wordCount++;
        }
    }

    /** Removes {@code word} and prunes the nodes that no longer lead to a word. */
    public void delete(String word) {
        Node node = root;
        int index = 0;
        while (index < word.length()) {
            int codePoint = word.codePointAt(index);
            index += Character.charCount(codePoint);
            charsVisited++;
            int edgeIndex = findEdge(node, codePoint);
            if (!edgeMatches(node, edgeIndex, codePoint)) {
                throw new TrieException("word '" + word + "' not found.");
            }
            node = node.edges.get(edgeIndex).child();
        }
        if (!node.terminal) {
            throw new TrieException("word '" + word + "' not found.");
        }

        node.terminal = false;
        size--;
        deletes++;

        // Decrement subtree word counts along the path.
        Node walkNode = root;
        walkNode.wordCount--;
        index = 0;
        while (index < word.length()) {
            int codePoint = word.codePointAt(index);
            index += Character.charCount(codePoint);
            int edgeIndex = findEdge(walkNode, codePoint);
            walkNode = walkNode.edges.get(edgeIndex).child();
            walkNode.wordCount--;
        }

        // Prune the first dead node on the path (its whole subtree is dead).
        Node parent = root;
        index = 0;
        while (index < word.length()) {
            int codePoint = word.codePointAt(index);
            index += Character.charCount(codePoint);
            int edgeIndex = findEdge(parent, codePoint);
            Node child = parent.edges.get(edgeIndex).child();
            if (child.wordCount == 0) {
                parent.edges.remove(edgeIndex);
                int pruned = countSubtree(child);
                prunedNodes += pruned;
                nodes -= pruned;
                return;
            }
            parent = child;
        }
    }

    private static int countSubtree(Node node) {
        int count = 0;
        List<Node> stack = new ArrayList<>();
        stack.add(node);
        while (!stack.isEmpty()) {
            Node current = stack.remove(stack.size() - 1);
            count++;
            for (Edge edge : current.edges) {
                stack.add(edge.child());
            }
        }
        return count;
    }

    /** Removes every word; counters are kept and the root remains. */
    public void clear() {
        root = new Node();
        size = 0;
        nodes = 1;
    }

    /** Replaces the contents with {@code words}, inserted in order. */
    public void build(List<String> words) {
        clear();
        builds++;
        for (String word : words) {
            insert(word);
        }
    }

    /** Whether {@code word} itself is stored. */
    public boolean contains(String word) {
        lookups++;
        Node node = walk(word);
        return node != null && node.terminal;
    }

    /** Whether at least one stored word begins with {@code prefix}. */
    public boolean startsWith(String prefix) {
        lookups++;
        Node node = walk(prefix);
        return node != null && node.wordCount > 0;
    }

    /** Number of stored words that begin with {@code prefix}. */
    public int count(String prefix) {
        lookups++;
        Node node = walk(prefix);
        return node == null ? 0 : node.wordCount;
    }

    /** All stored words beginning with {@code prefix}, in code-point order. */
    public List<String> keys(String prefix) {
        lookups++;
        Node node = walk(prefix);
        if (node == null) {
            return new ArrayList<>();
        }
        return collect(node, prefix);
    }

    /** Longest stored word that is a prefix of {@code text}. */
    public String longestPrefix(String text) {
        lookups++;
        Node node = root;
        int best = -1;
        int index = 0;
        while (index < text.length()) {
            int codePoint = text.codePointAt(index);
            charsVisited++;
            int edgeIndex = findEdge(node, codePoint);
            if (!edgeMatches(node, edgeIndex, codePoint)) {
                break;
            }
            node = node.edges.get(edgeIndex).child();
            index += Character.charCount(codePoint);
            if (node.terminal) {
                best = index;
            }
        }
        if (best < 0) {
            throw new TrieException("no stored word is a prefix of '" + text + "'.");
        }
        return text.substring(0, best);
    }

    /** Every stored word in code-point order (no counters change). */
    public List<String> allWords() {
        return collect(root, "");
    }

    /** Maximum depth in edges: the longest stored word's code-point length. */
    public int height() {
        int best = 0;
        List<Node> stackNodes = new ArrayList<>();
        List<Integer> stackDepths = new ArrayList<>();
        stackNodes.add(root);
        stackDepths.add(0);
        while (!stackNodes.isEmpty()) {
            Node node = stackNodes.remove(stackNodes.size() - 1);
            int depth = stackDepths.remove(stackDepths.size() - 1);
            if (depth > best) {
                best = depth;
            }
            for (Edge edge : node.edges) {
                stackNodes.add(edge.child());
                stackDepths.add(depth + 1);
            }
        }
        return best;
    }

    /**
     * Pre-order dump of the nodes below the root, children in code-point
     * order. Two spaces of indent per edge below the root's children.
     */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        List<Node> stackNodes = new ArrayList<>();
        List<Integer> stackDepths = new ArrayList<>();
        List<Integer> stackCodePoints = new ArrayList<>();
        List<Edge> topEdges = root.edges;
        for (int index = topEdges.size() - 1; index >= 0; index--) {
            Edge edge = topEdges.get(index);
            stackNodes.add(edge.child());
            stackDepths.add(0);
            stackCodePoints.add(edge.codePoint());
        }
        while (!stackNodes.isEmpty()) {
            Node node = stackNodes.remove(stackNodes.size() - 1);
            int depth = stackDepths.remove(stackDepths.size() - 1);
            int codePoint = stackCodePoints.remove(stackCodePoints.size() - 1);
            String marker = node.terminal ? ", terminal" : "";
            lines.add("  ".repeat(depth) + formatCodePoint(codePoint) + " "
                    + displayChar(codePoint) + " (words=" + node.wordCount + marker + ")");
            List<Edge> edges = node.edges;
            for (int index = edges.size() - 1; index >= 0; index--) {
                Edge edge = edges.get(index);
                stackNodes.add(edge.child());
                stackDepths.add(depth + 1);
                stackCodePoints.add(edge.codePoint());
            }
        }
        return lines;
    }

    private List<String> collect(Node start, String prefix) {
        List<String> words = new ArrayList<>();
        if (start.terminal) {
            words.add(prefix);
        }
        StringBuilder path = new StringBuilder(prefix);
        List<Node> stackNodes = new ArrayList<>();
        List<Integer> stackNext = new ArrayList<>();
        List<Integer> stackWidths = new ArrayList<>();
        stackNodes.add(start);
        stackNext.add(0);
        stackWidths.add(0);
        while (!stackNodes.isEmpty()) {
            int top = stackNodes.size() - 1;
            Node current = stackNodes.get(top);
            int index = stackNext.get(top);
            if (index < current.edges.size()) {
                stackNext.set(top, index + 1);
                Edge edge = current.edges.get(index);
                int width = Character.charCount(edge.codePoint());
                path.appendCodePoint(edge.codePoint());
                if (edge.child().terminal) {
                    words.add(path.toString());
                }
                stackNodes.add(edge.child());
                stackNext.add(0);
                stackWidths.add(width);
            } else {
                int width = stackWidths.remove(top);
                stackNext.remove(top);
                stackNodes.remove(top);
                if (!stackNodes.isEmpty()) {
                    path.setLength(path.length() - width);
                }
            }
        }
        return words;
    }

    /** {@code U+0061} style label: uppercase hex, at least four digits. */
    public static String formatCodePoint(int codePoint) {
        return String.format("U+%04X", codePoint);
    }

    /** The character itself, or {@code \\uXXXX} for C0 controls and DEL. */
    public static String displayChar(int codePoint) {
        if (codePoint < 0x20 || codePoint == 0x7F) {
            return String.format("\\u%04X", codePoint);
        }
        return new String(Character.toChars(codePoint));
    }
}
