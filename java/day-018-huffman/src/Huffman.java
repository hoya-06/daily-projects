import java.util.ArrayList;
import java.util.List;

/**
 * Day 18 — Huffman coding over Unicode code points, built from scratch.
 *
 * <p>No library heap, sort, hash map or compression helper is used:
 * <ul>
 *   <li><b>Symbols</b> are Unicode code points held in {@code int} arrays
 *       (Korean Hangul, emoji, U+E000 and an embedded NUL are each distinct).</li>
 *   <li><b>Frequency table</b> — sorted parallel arrays of symbol and
 *       frequency searched and inserted by binary search.</li>
 *   <li><b>Tree builder</b> — a hand-written array-backed binary min-heap of
 *       {@code (frequency, order_seq, node_id)} entries; tie-break by
 *       smallest frequency, then smallest sequence number. Leaves get
 *       sequences {@code 0..n-1} in code-point order and each merged internal
 *       node gets the next strictly increasing sequence.</li>
 *   <li><b>Codes</b> — left edges are {@code 0}, right edges {@code 1}; the
 *       code table comes from an iterative traversal with an explicit stack
 *       (no recursion) and is listed in Unicode code-point order. A single
 *       symbol tree assigns the code {@code "0"}.</li>
 *   <li><b>Encode / decode</b> — strict bitstring validation.</li>
 * </ul>
 */
public final class Huffman {

    /** Largest frequency accepted by {@code freq} and by frequency summation. */
    public static final long MAX_FREQUENCY = 9223372036854775807L;

    /** One Huffman tree node (a leaf when {@code isLeaf} is true). */
    private static final class Node {
        long freq;
        int seq;
        int nodeId;
        int left = -1;
        int right = -1;
        int parent = -1;
        int edgeBit = 0;
        boolean isLeaf;
        int symbol = -1;
    }

    /**
     * Array-backed binary min-heap of tree nodes with counted comparisons.
     *
     * <p>Sift-up counts one comparison per iteration (the entry against its
     * parent). Sift-down counts one comparison between the right and left
     * child when a right child exists, plus one comparison between the chosen
     * child and the entry per iteration.
     */
    private static final class MinHeap {
        Node[] items = new Node[8];
        int size;
        long pushes;
        long pops;
        long comparisons;

        private static boolean less(Node left, Node right) {
            if (left.freq != right.freq) {
                return left.freq < right.freq;
            }
            return left.seq < right.seq;
        }

        void push(Node node) {
            pushes++;
            if (size == items.length) {
                Node[] grown = new Node[items.length * 2];
                System.arraycopy(items, 0, grown, 0, size);
                items = grown;
            }
            items[size] = node;
            int index = size;
            size++;
            while (index > 0) {
                int parent = (index - 1) / 2;
                comparisons++;
                if (less(items[index], items[parent])) {
                    Node swap = items[index];
                    items[index] = items[parent];
                    items[parent] = swap;
                    index = parent;
                } else {
                    break;
                }
            }
        }

        Node pop() {
            pops++;
            Node top = items[0];
            size--;
            Node last = items[size];
            items[size] = null;
            if (size == 0) {
                return top;
            }
            items[0] = last;
            int index = 0;
            while (true) {
                int left = 2 * index + 1;
                if (left >= size) {
                    break;
                }
                int best = left;
                int right = left + 1;
                if (right < size) {
                    comparisons++;
                    if (less(items[right], items[left])) {
                        best = right;
                    }
                }
                comparisons++;
                if (less(items[best], items[index])) {
                    Node swap = items[index];
                    items[index] = items[best];
                    items[best] = swap;
                    index = best;
                } else {
                    break;
                }
            }
            return top;
        }
    }

    // Current text (code points) and the sorted frequency table.
    private int[] text = new int[0];
    private int[] symbols = new int[0];
    private long[] freqs = new long[0];
    private int freqCount;

    // Currently built tree and code table.
    private Node[] nodes = new Node[0];
    private int nodeCount;
    private int rootId = -1;
    private boolean built;
    private String[] codes = new String[0];

    // Cumulative counters (kept across clear).
    private long builds;
    private long heapPushes;
    private long heapPops;
    private long comparisons;
    private long merges;
    private long encodes;
    private long decodes;
    private long encodedBits;
    private long decodedChars;

    // Last encode result (reset by clear, not by text/freq/build).
    private String lastEncoded;
    private Long lastCodeLength;

    // -- display helpers ---------------------------------------------------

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

    // -- text and frequency table ------------------------------------------

    public int symbolCount() {
        return freqCount;
    }

    public int treeNodes() {
        return built ? nodeCount : 0;
    }

    public boolean built() {
        return built;
    }

    public long builds() {
        return builds;
    }

    public long heapPushes() {
        return heapPushes;
    }

    public long heapPops() {
        return heapPops;
    }

    public long comparisons() {
        return comparisons;
    }

    public long merges() {
        return merges;
    }

    public long encodes() {
        return encodes;
    }

    public long decodes() {
        return decodes;
    }

    public long encodedBits() {
        return encodedBits;
    }

    public long decodedChars() {
        return decodedChars;
    }

    public Long lastCodeLength() {
        return lastCodeLength;
    }

    public int[] text() {
        return text.clone();
    }

    private void invalidateTree() {
        nodes = new Node[0];
        nodeCount = 0;
        rootId = -1;
        built = false;
        codes = new String[0];
    }

    private int lowerBound(int symbol) {
        int low = 0;
        int high = freqCount;
        while (low < high) {
            int middle = (low + high) >>> 1;
            if (symbols[middle] < symbol) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return low;
    }

    private void ensureFrequencyCapacity(int needed) {
        if (needed <= symbols.length) {
            return;
        }
        int capacity = symbols.length == 0 ? 8 : symbols.length;
        while (capacity < needed) {
            capacity *= 2;
        }
        int[] newSymbols = new int[capacity];
        long[] newFreqs = new long[capacity];
        System.arraycopy(symbols, 0, newSymbols, 0, freqCount);
        System.arraycopy(freqs, 0, newFreqs, 0, freqCount);
        symbols = newSymbols;
        freqs = newFreqs;
    }

    private void insertEntry(int index, int symbol, long frequency) {
        ensureFrequencyCapacity(freqCount + 1);
        for (int i = freqCount; i > index; i--) {
            symbols[i] = symbols[i - 1];
            freqs[i] = freqs[i - 1];
        }
        symbols[index] = symbol;
        freqs[index] = frequency;
        freqCount++;
    }

    /** Replaces the text and rebuilds the frequency table from its counts. */
    public void setText(String input) {
        int[] codePoints = input == null || input.isEmpty() ? new int[0] : input.codePoints().toArray();
        freqCount = 0;
        for (int codePoint : codePoints) {
            int index = lowerBound(codePoint);
            if (index < freqCount && symbols[index] == codePoint) {
                freqs[index]++;
            } else {
                insertEntry(index, codePoint, 1L);
            }
        }
        text = codePoints;
        invalidateTree();
    }

    /** Sets the text to empty (and therefore the frequency table too). */
    public void clearText() {
        text = new int[0];
        freqCount = 0;
        invalidateTree();
    }

    /** Sets one symbol's frequency; a count of 0 removes the symbol. */
    public void setFreq(int symbol, long count) {
        int index = lowerBound(symbol);
        boolean found = index < freqCount && symbols[index] == symbol;
        if (count == 0) {
            if (found) {
                for (int i = index; i < freqCount - 1; i++) {
                    symbols[i] = symbols[i + 1];
                    freqs[i] = freqs[i + 1];
                }
                freqCount--;
            }
        } else if (found) {
            freqs[index] = count;
        } else {
            insertEntry(index, symbol, count);
        }
        invalidateTree();
    }

    // -- building -----------------------------------------------------------

    /** Builds the deterministic Huffman tree and code table. */
    public void build() throws HuffmanException {
        int count = freqCount;
        if (count == 0) {
            throw new HuffmanException("cannot build a Huffman tree with no symbols.");
        }
        Node[] localNodes = new Node[2 * count - 1];
        for (int index = 0; index < count; index++) {
            Node leaf = new Node();
            leaf.freq = freqs[index];
            leaf.seq = index;
            leaf.nodeId = index;
            leaf.isLeaf = true;
            leaf.symbol = symbols[index];
            localNodes[index] = leaf;
        }

        MinHeap heap = new MinHeap();
        for (int index = 0; index < count; index++) {
            heap.push(localNodes[index]);
        }

        int localNodeCount = count;
        long localMerges = 0;
        while (heap.size > 1) {
            Node first = heap.pop();
            Node second = heap.pop();
            if (first.freq > MAX_FREQUENCY - second.freq) {
                throw new HuffmanException("frequency overflow.");
            }
            Node merged = new Node();
            merged.freq = first.freq + second.freq;
            merged.seq = localNodeCount;
            merged.nodeId = localNodeCount;
            merged.left = first.nodeId;
            merged.right = second.nodeId;
            first.parent = localNodeCount;
            first.edgeBit = 0;
            second.parent = localNodeCount;
            second.edgeBit = 1;
            localNodes[localNodeCount] = merged;
            heap.push(merged);
            localNodeCount++;
            localMerges++;
        }

        int localRoot = heap.items[0].nodeId;

        // Commit the tree and the counters only after the whole build worked.
        nodes = localNodes;
        nodeCount = localNodeCount;
        rootId = localRoot;
        built = true;
        builds++;
        heapPushes += heap.pushes;
        heapPops += heap.pops;
        comparisons += heap.comparisons;
        merges += localMerges;
        codes = generateCodes(localNodes, localRoot, count);
    }

    /** Code table in code-point order from an iterative tree traversal. */
    private static String[] generateCodes(Node[] nodes, int rootId, int count) {
        String[] result = new String[count];
        if (count == 1) {
            result[0] = "0";
            return result;
        }
        int[] stack = new int[count + 1];
        int top = 0;
        stack[top++] = rootId;
        while (top > 0) {
            int id = stack[--top];
            Node node = nodes[id];
            if (node.isLeaf) {
                StringBuilder bits = new StringBuilder();
                int current = id;
                while (nodes[current].parent != -1) {
                    bits.append(nodes[current].edgeBit == 1 ? '1' : '0');
                    current = nodes[current].parent;
                }
                bits.reverse();
                result[id] = bits.toString();
            } else {
                stack[top++] = node.right;
                stack[top++] = node.left;
            }
        }
        return result;
    }

    // -- queries ------------------------------------------------------------

    /** {@code codes}: one line per symbol in code-point order. */
    public List<String> codesLines() throws HuffmanException {
        if (!built) {
            throw new HuffmanException("no Huffman tree has been built.");
        }
        List<String> lines = new ArrayList<>(freqCount);
        for (int index = 0; index < freqCount; index++) {
            lines.add(displayChar(symbols[index]) + " (" + formatCodePoint(symbols[index])
                    + ", freq=" + freqs[index] + "): " + codes[index]);
        }
        return lines;
    }

    /** {@code tree}: deterministic pre-order listing with 2-space indentation. */
    public List<String> treeLines() throws HuffmanException {
        if (!built) {
            throw new HuffmanException("no Huffman tree has been built.");
        }
        List<String> lines = new ArrayList<>(nodeCount);
        int[] nodeStack = new int[nodeCount];
        int[] depthStack = new int[nodeCount];
        int top = 0;
        nodeStack[top] = rootId;
        depthStack[top] = 0;
        top++;
        while (top > 0) {
            top--;
            int id = nodeStack[top];
            int depth = depthStack[top];
            Node node = nodes[id];
            StringBuilder indent = new StringBuilder();
            for (int pad = 0; pad < depth * 2; pad++) {
                indent.append(' ');
            }
            if (node.isLeaf) {
                lines.add(indent + "freq=" + node.freq + " " + displayChar(node.symbol)
                        + " (" + formatCodePoint(node.symbol) + ")");
            } else {
                lines.add(indent + "freq=" + node.freq + " internal");
                nodeStack[top] = node.right;
                depthStack[top] = depth + 1;
                top++;
                nodeStack[top] = node.left;
                depthStack[top] = depth + 1;
                top++;
            }
        }
        return lines;
    }

    /** {@code dump}: read-only view of the frequency table and build state. */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>(freqCount + 2);
        lines.add("symbols: " + freqCount);
        lines.add("built: " + (built ? "yes" : "no"));
        for (int index = 0; index < freqCount; index++) {
            lines.add(displayChar(symbols[index]) + " (" + formatCodePoint(symbols[index])
                    + "): " + freqs[index]);
        }
        return lines;
    }

    // -- encode / decode ----------------------------------------------------

    /** Encodes {@code input} (or the current text when null) into a bitstring. */
    public String encode(String input) throws HuffmanException {
        if (!built) {
            throw new HuffmanException("no Huffman tree has been built.");
        }
        int[] codePoints = input == null
                ? text
                : (input.isEmpty() ? new int[0] : input.codePoints().toArray());
        StringBuilder bits = new StringBuilder();
        for (int codePoint : codePoints) {
            int index = lowerBound(codePoint);
            if (index >= freqCount || symbols[index] != codePoint) {
                throw new HuffmanException("symbol " + displayChar(codePoint) + " ("
                        + formatCodePoint(codePoint) + ") is not in the frequency table.");
            }
            bits.append(codes[index]);
        }
        String result = bits.toString();
        encodes++;
        encodedBits += result.length();
        lastEncoded = result;
        lastCodeLength = (long) result.length();
        return result;
    }

    /** Decodes a strict bitstring and returns the decoded characters. */
    public String decode(String input) throws HuffmanException {
        if (!built) {
            throw new HuffmanException("no Huffman tree has been built.");
        }
        String raw = input == null ? "" : input;
        int[] decoded = new int[raw.length() + 1];
        int length = 0;

        if (nodes[rootId].isLeaf) {
            // Single-symbol tree: the only code is "0".
            int symbol = nodes[rootId].symbol;
            for (int i = 0; i < raw.length(); ) {
                int codePoint = raw.codePointAt(i);
                i += Character.charCount(codePoint);
                if (codePoint == '0') {
                    decoded[length++] = symbol;
                } else if (codePoint == '1') {
                    throw new HuffmanException(
                            "invalid bitstring: bit '1' does not match any code.");
                } else {
                    throw unexpectedCharacter(codePoint);
                }
            }
        } else {
            int current = rootId;
            for (int i = 0; i < raw.length(); ) {
                int codePoint = raw.codePointAt(i);
                i += Character.charCount(codePoint);
                if (codePoint == '0') {
                    current = nodes[current].left;
                } else if (codePoint == '1') {
                    current = nodes[current].right;
                } else {
                    throw unexpectedCharacter(codePoint);
                }
                Node node = nodes[current];
                if (node.isLeaf) {
                    decoded[length++] = node.symbol;
                    current = rootId;
                }
            }
            if (current != rootId) {
                throw new HuffmanException("invalid bitstring: incomplete code at end.");
            }
        }

        decodes++;
        decodedChars += length;
        return new String(decoded, 0, length);
    }

    private static HuffmanException unexpectedCharacter(int codePoint) {
        return new HuffmanException("invalid bitstring: unexpected character '"
                + displayChar(codePoint) + "'.");
    }

    // -- reset --------------------------------------------------------------

    /** Drops text, frequencies, tree and the last encode; keeps counters. */
    public void clear() {
        text = new int[0];
        freqCount = 0;
        invalidateTree();
        lastEncoded = null;
        lastCodeLength = null;
    }
}
