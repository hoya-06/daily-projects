import java.util.ArrayList;
import java.util.List;

/**
 * Day 10 — a binary search tree built from scratch.
 *
 * <p>The base class holds everything the two variants share: key lookup,
 * insertion, deletion with in-order successor replacement, extremes and
 * neighbours, the four traversals, the pruned range query, the dump and the
 * statistics counters. {@link PlainTree} leaves the path unfixed;
 * {@link AvlTree} overrides {@link #fix(BstNode)} to restore the AVL
 * balance by rotation.
 *
 * <p>Every operation is iterative with an explicit stack, so a pathologically
 * skewed plain tree never exhausts the call stack. Heights are maintained in
 * both variants (empty tree height 0, leaf height 1) and the balance factor
 * of a node is {@code height(left) - height(right)}.
 *
 * <p>{@code comparisons} counts key-to-key comparisons: one per node visited
 * while searching, inserting, deleting or finding a predecessor/successor,
 * and two per node visited by {@code between} (against the lower and the
 * upper bound). Pointer-only walks — {@code min}, {@code max}, the successor
 * walk inside {@code delete} and every traversal — add none.
 */
public abstract class BinarySearchTree {

    BstNode root;
    int size;
    int comparisons;
    int rotations;
    int ll;
    int rr;
    int lr;
    int rl;
    int deletes;
    int deletesLeaf;
    int deletesOneChild;
    int deletesTwoChildren;

    /** {@code plain} or {@code avl}. */
    public abstract String variantName();

    /** Whether the variant rebalances (AVL). */
    public abstract boolean balanced();

    /** Hook called on the way up from a structural change. */
    protected BstNode fix(BstNode node) {
        return node;
    }

    // -- small helpers ------------------------------------------------------

    static int heightOf(BstNode node) {
        return node == null ? 0 : node.height;
    }

    static int balanceOf(BstNode node) {
        if (node == null) {
            return 0;
        }
        return heightOf(node.left) - heightOf(node.right);
    }

    /** Single right rotation (LL case): the left child becomes the root. */
    static BstNode rotateRight(BstNode node) {
        BstNode pivot = node.left;
        node.left = pivot.right;
        pivot.right = node;
        node.height = 1 + Math.max(heightOf(node.left), heightOf(node.right));
        pivot.height = 1 + Math.max(heightOf(pivot.left), heightOf(pivot.right));
        return pivot;
    }

    /** Single left rotation (RR case): the right child becomes the root. */
    static BstNode rotateLeft(BstNode node) {
        BstNode pivot = node.right;
        node.right = pivot.left;
        pivot.left = node;
        node.height = 1 + Math.max(heightOf(node.left), heightOf(node.right));
        pivot.height = 1 + Math.max(heightOf(pivot.left), heightOf(pivot.right));
        return pivot;
    }

    private record Step(BstNode node, boolean right) {
    }

    /**
     * Reattaches {@code subtree} along {@code chain} (top to bottom), refreshing
     * heights, and returns the new root of the changed subtree.
     */
    private BstNode walkUp(List<Step> chain, BstNode subtree) {
        for (int index = chain.size() - 1; index >= 0; index--) {
            Step step = chain.get(index);
            BstNode node = step.node();
            if (step.right()) {
                node.right = subtree;
            } else {
                node.left = subtree;
            }
            node.height = 1 + Math.max(heightOf(node.left), heightOf(node.right));
            subtree = fix(node);
        }
        return subtree;
    }

    // -- lookups ------------------------------------------------------------

    private BstNode find(String key) {
        BstNode node = root;
        while (node != null) {
            comparisons++;
            int result = KeyOrder.compare(key, node.key);
            if (result == 0) {
                return node;
            }
            node = result < 0 ? node.left : node.right;
        }
        return null;
    }

    /** Returns the value stored under {@code key}, or throws {@link TreeException}. */
    public String search(String key) {
        BstNode node = find(key);
        if (node == null) {
            throw new TreeException("key '" + key + "' not found.");
        }
        return node.value;
    }

    /** Whether {@code key} is in the tree. */
    public boolean contains(String key) {
        return find(key) != null;
    }

    // -- insert -------------------------------------------------------------

    /**
     * Inserts or updates {@code key}; returns {@code true} when an existing
     * value was overwritten.
     */
    public boolean insert(String key, String value) {
        List<Step> chain = new ArrayList<>();
        BstNode node = root;
        while (node != null) {
            comparisons++;
            int result = KeyOrder.compare(key, node.key);
            if (result == 0) {
                node.value = value;
                return true;
            }
            if (result < 0) {
                chain.add(new Step(node, false));
                node = node.left;
            } else {
                chain.add(new Step(node, true));
                node = node.right;
            }
        }
        root = walkUp(chain, new BstNode(key, value));
        size++;
        return false;
    }

    // -- delete -------------------------------------------------------------

    /** Removes {@code key}; throws {@link TreeException} when it is not present. */
    public void delete(String key) {
        List<Step> chain = new ArrayList<>();
        BstNode node = root;
        while (node != null) {
            comparisons++;
            int result = KeyOrder.compare(key, node.key);
            if (result == 0) {
                break;
            }
            if (result < 0) {
                chain.add(new Step(node, false));
                node = node.left;
            } else {
                chain.add(new Step(node, true));
                node = node.right;
            }
        }
        if (node == null) {
            throw new TreeException("key '" + key + "' not found.");
        }

        BstNode target = node;
        int deleteCase;
        if (target.left == null && target.right == null) {
            deleteCase = 0;
            root = walkUp(chain, null);
        } else if (target.left == null || target.right == null) {
            deleteCase = 1;
            BstNode onlyChild = target.left == null ? target.right : target.left;
            root = walkUp(chain, onlyChild);
        } else {
            deleteCase = 2;
            // In-order successor: the leftmost node of the right subtree.
            List<Step> successorChain = new ArrayList<>();
            BstNode successor = target.right;
            while (successor.left != null) {
                successorChain.add(new Step(successor, false));
                successor = successor.left;
            }
            target.key = successor.key;
            target.value = successor.value;
            BstNode newRight = walkUp(successorChain, successor.right);
            List<Step> targetChain = new ArrayList<>(chain);
            targetChain.add(new Step(target, true));
            root = walkUp(targetChain, newRight);
        }

        size--;
        deletes++;
        if (deleteCase == 0) {
            deletesLeaf++;
        } else if (deleteCase == 1) {
            deletesOneChild++;
        } else {
            deletesTwoChildren++;
        }
    }

    // -- extremes and neighbours -------------------------------------------

    /** The smallest key; throws {@link TreeException} on an empty tree. */
    public String minKey() {
        if (root == null) {
            throw new TreeException("tree is empty.");
        }
        BstNode node = root;
        while (node.left != null) {
            node = node.left;
        }
        return node.key;
    }

    /** The largest key; throws {@link TreeException} on an empty tree. */
    public String maxKey() {
        if (root == null) {
            throw new TreeException("tree is empty.");
        }
        BstNode node = root;
        while (node.right != null) {
            node = node.right;
        }
        return node.key;
    }

    /** The largest key strictly less than {@code key}. */
    public String predecessor(String key) {
        BstNode node = root;
        BstNode candidate = null;
        while (node != null) {
            comparisons++;
            if (KeyOrder.compare(key, node.key) <= 0) {
                node = node.left;
            } else {
                candidate = node;
                node = node.right;
            }
        }
        if (candidate == null) {
            throw new TreeException("key '" + key + "' has no predecessor.");
        }
        return candidate.key;
    }

    /** The smallest key strictly greater than {@code key}. */
    public String successor(String key) {
        BstNode node = root;
        BstNode candidate = null;
        while (node != null) {
            comparisons++;
            if (KeyOrder.compare(key, node.key) >= 0) {
                node = node.right;
            } else {
                candidate = node;
                node = node.left;
            }
        }
        if (candidate == null) {
            throw new TreeException("key '" + key + "' has no successor.");
        }
        return candidate.key;
    }

    // -- shape and contents -------------------------------------------------

    public BstNode root() {
        return root;
    }

    public int size() {
        return size;
    }

    public int height() {
        return heightOf(root);
    }

    /** Number of nodes without children (0 when empty). */
    public int leaves() {
        if (root == null) {
            return 0;
        }
        int count = 0;
        List<BstNode> stack = new ArrayList<>();
        stack.add(root);
        while (!stack.isEmpty()) {
            BstNode node = stack.remove(stack.size() - 1);
            if (node.left == null && node.right == null) {
                count++;
            } else {
                if (node.left != null) {
                    stack.add(node.left);
                }
                if (node.right != null) {
                    stack.add(node.right);
                }
            }
        }
        return count;
    }

    /** Removes every node; the statistics counters are kept. */
    public void clear() {
        root = null;
        size = 0;
    }

    /** All keys in ascending order (in-order traversal). */
    public List<String> keys() {
        return traverse("inorder");
    }

    /** Returns the keys in the requested traversal order. */
    public List<String> traverse(String order) {
        List<String> result = new ArrayList<>();
        if (root == null) {
            return result;
        }
        switch (order) {
            case "inorder" -> {
                List<BstNode> stack = new ArrayList<>();
                BstNode node = root;
                while (!stack.isEmpty() || node != null) {
                    while (node != null) {
                        stack.add(node);
                        node = node.left;
                    }
                    node = stack.remove(stack.size() - 1);
                    result.add(node.key);
                    node = node.right;
                }
            }
            case "preorder" -> {
                List<BstNode> stack = new ArrayList<>();
                stack.add(root);
                while (!stack.isEmpty()) {
                    BstNode node = stack.remove(stack.size() - 1);
                    result.add(node.key);
                    if (node.right != null) {
                        stack.add(node.right);
                    }
                    if (node.left != null) {
                        stack.add(node.left);
                    }
                }
            }
            case "postorder" -> {
                List<BstNode> nodeStack = new ArrayList<>();
                List<Boolean> visitedStack = new ArrayList<>();
                nodeStack.add(root);
                visitedStack.add(Boolean.FALSE);
                while (!nodeStack.isEmpty()) {
                    BstNode node = nodeStack.remove(nodeStack.size() - 1);
                    boolean visited = visitedStack.remove(visitedStack.size() - 1);
                    if (visited) {
                        result.add(node.key);
                    } else {
                        nodeStack.add(node);
                        visitedStack.add(Boolean.TRUE);
                        if (node.right != null) {
                            nodeStack.add(node.right);
                            visitedStack.add(Boolean.FALSE);
                        }
                        if (node.left != null) {
                            nodeStack.add(node.left);
                            visitedStack.add(Boolean.FALSE);
                        }
                    }
                }
            }
            case "level" -> {
                List<BstNode> queue = new ArrayList<>();
                queue.add(root);
                int head = 0;
                while (head < queue.size()) {
                    BstNode node = queue.get(head);
                    head++;
                    result.add(node.key);
                    if (node.left != null) {
                        queue.add(node.left);
                    }
                    if (node.right != null) {
                        queue.add(node.right);
                    }
                }
            }
            default -> throw new IllegalArgumentException("unknown traversal order '" + order + "'");
        }
        return result;
    }

    private static final class RangeFrame {
        final BstNode node;
        int stage;
        int cmpLow;
        int cmpHigh;

        RangeFrame(BstNode node) {
            this.node = node;
        }
    }

    /**
     * Keys {@code low <= key <= high} in ascending order: a pruned in-order walk
     * where the left subtree is visited only when {@code low <= node.key} and
     * the right subtree only when {@code node.key <= high}. Each visited node
     * costs two comparisons against the bounds.
     */
    public List<String> between(String low, String high) {
        List<String> result = new ArrayList<>();
        if (root == null) {
            return result;
        }
        List<RangeFrame> stack = new ArrayList<>();
        stack.add(new RangeFrame(root));
        while (!stack.isEmpty()) {
            RangeFrame frame = stack.get(stack.size() - 1);
            BstNode node = frame.node;
            if (frame.stage == 0) {
                comparisons++;
                frame.cmpLow = KeyOrder.compare(low, node.key);
                frame.stage = 1;
                if (frame.cmpLow <= 0 && node.left != null) {
                    stack.add(new RangeFrame(node.left));
                }
            } else if (frame.stage == 1) {
                comparisons++;
                frame.cmpHigh = KeyOrder.compare(node.key, high);
                if (frame.cmpLow <= 0 && frame.cmpHigh <= 0) {
                    result.add(node.key);
                }
                frame.stage = 2;
                if (frame.cmpHigh <= 0 && node.right != null) {
                    stack.add(new RangeFrame(node.right));
                }
            } else {
                stack.remove(stack.size() - 1);
            }
        }
        return result;
    }

    private record DumpItem(BstNode node, int depth) {
    }

    /**
     * One line per node in pre-order: {@code <indent>key=value (h=H, bf=B)},
     * where the indent is two spaces per depth.
     */
    public List<String> dumpLines() {
        List<String> lines = new ArrayList<>();
        if (root == null) {
            return lines;
        }
        List<DumpItem> stack = new ArrayList<>();
        stack.add(new DumpItem(root, 0));
        while (!stack.isEmpty()) {
            DumpItem item = stack.remove(stack.size() - 1);
            BstNode node = item.node();
            lines.add("  ".repeat(item.depth()) + node.key + "=" + node.value
                    + " (h=" + node.height + ", bf=" + balanceOf(node) + ")");
            if (node.right != null) {
                stack.add(new DumpItem(node.right, item.depth() + 1));
            }
            if (node.left != null) {
                stack.add(new DumpItem(node.left, item.depth() + 1));
            }
        }
        return lines;
    }

    // -- statistics accessors ----------------------------------------------

    public int comparisons() {
        return comparisons;
    }

    public int rotations() {
        return rotations;
    }

    public int ll() {
        return ll;
    }

    public int rr() {
        return rr;
    }

    public int lr() {
        return lr;
    }

    public int rl() {
        return rl;
    }

    public int deletes() {
        return deletes;
    }

    public int deletesLeaf() {
        return deletesLeaf;
    }

    public int deletesOneChild() {
        return deletesOneChild;
    }

    public int deletesTwoChildren() {
        return deletesTwoChildren;
    }
}
