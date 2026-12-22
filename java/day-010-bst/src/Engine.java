import java.util.ArrayList;
import java.util.List;

/**
 * Day 10 — executing a parsed script against a binary search tree.
 *
 * <p>Operations run in order and output-producing commands collect one line
 * each. A runtime failure (a missing key, an empty tree, no predecessor or
 * successor) throws {@link ScriptException} at the position of the failing
 * command; the partial output is never returned.
 */
public final class Engine {

    private Engine() {
        // utility class
    }

    /** Formats keys as {@code [a, b, c]} ({@code []} when empty). */
    public static String formatKeys(List<String> keys) {
        StringBuilder out = new StringBuilder("[");
        for (int index = 0; index < keys.size(); index++) {
            if (index > 0) {
                out.append(", ");
            }
            out.append(keys.get(index));
        }
        return out.append(']').toString();
    }

    /** Creates the tree for {@code plain} or {@code avl}. */
    public static BinarySearchTree makeTree(String variant) {
        if (variant.equals("plain")) {
            return new PlainTree();
        }
        if (variant.equals("avl")) {
            return new AvlTree();
        }
        throw new IllegalArgumentException("unknown variant '" + variant + "'");
    }

    /**
     * Runs {@code ops} on a fresh tree and returns its outputs and statistics.
     *
     * @throws ScriptException when an operation fails at runtime
     */
    public static RunResult execute(List<Op> ops, String variant) throws ScriptException {
        BinarySearchTree tree = makeTree(variant);
        List<String> lines = new ArrayList<>();
        int operations = 0;
        int inserts = 0;
        int overwrites = 0;
        int lookups = 0;
        int peakNodes = 0;

        for (Op op : ops) {
            try {
                switch (op.kind()) {
                    case "insert" -> {
                        boolean replaced = tree.insert(op.key() == null ? "" : op.key(),
                                op.value() == null ? "" : op.value());
                        inserts++;
                        if (replaced) {
                            overwrites++;
                        }
                    }
                    case "search" -> {
                        lines.add(tree.search(op.key() == null ? "" : op.key()));
                        lookups++;
                    }
                    case "contains" -> {
                        lines.add(tree.contains(op.key() == null ? "" : op.key())
                                ? "true" : "false");
                        lookups++;
                    }
                    case "delete" -> tree.delete(op.key() == null ? "" : op.key());
                    case "min" -> lines.add(tree.minKey());
                    case "max" -> lines.add(tree.maxKey());
                    case "predecessor" -> lines.add(tree.predecessor(
                            op.key() == null ? "" : op.key()));
                    case "successor" -> lines.add(tree.successor(
                            op.key() == null ? "" : op.key()));
                    case "height" -> lines.add(Integer.toString(tree.height()));
                    case "size" -> lines.add(Integer.toString(tree.size()));
                    case "empty" -> lines.add(tree.size() == 0 ? "true" : "false");
                    case "clear" -> tree.clear();
                    case "traversal" -> lines.add(formatKeys(tree.traverse(
                            op.key() == null ? "" : op.key())));
                    case "between" -> lines.add(formatKeys(tree.between(
                            op.key() == null ? "" : op.key(),
                            op.value() == null ? "" : op.value())));
                    case "dump" -> lines.addAll(tree.dumpLines());
                    default -> throw new ScriptException(op.line(), op.column(),
                            "unknown command '" + op.kind() + "'.");
                }
            } catch (TreeException e) {
                throw new ScriptException(op.line(), op.column(), e.getMessage());
            }

            operations++;
            if (tree.size() > peakNodes) {
                peakNodes = tree.size();
            }
        }

        StringBuilder output = new StringBuilder();
        for (String line : lines) {
            output.append(line).append('\n');
        }
        boolean balanced = tree.balanced();
        return new RunResult(tree.variantName(), tree.size(), peakNodes, tree.height(),
                tree.leaves(), operations, inserts, overwrites, tree.deletes(),
                tree.deletesLeaf(), tree.deletesOneChild(), tree.deletesTwoChildren(), lookups,
                tree.comparisons(), balanced ? tree.rotations() : null,
                balanced ? tree.ll() : null, balanced ? tree.rr() : null,
                balanced ? tree.lr() : null, balanced ? tree.rl() : null, tree.keys(),
                output.toString());
    }
}
