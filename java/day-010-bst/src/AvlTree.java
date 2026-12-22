/**
 * Day 10 — a self-balancing AVL tree.
 *
 * <p>After every insert and delete, {@link #fix(BstNode)} checks the balance
 * factor {@code height(left) - height(right)} of each node on the path back to
 * the root and repairs a node that leaves {@code -1..1} with one of four
 * rotation cases:
 *
 * <ul>
 *   <li>{@code LL} — left-heavy, left child balanced or left-heavy: one right rotation;</li>
 *   <li>{@code RR} — right-heavy, right child balanced or right-heavy: one left rotation;</li>
 *   <li>{@code LR} — left-heavy, left child right-heavy: left rotate the child, right rotate the node;</li>
 *   <li>{@code RL} — right-heavy, right child left-heavy: right rotate the child, left rotate the node.</li>
 * </ul>
 *
 * <p>{@code ll}, {@code rr}, {@code lr} and {@code rl} count rebalance events
 * of each case; {@code rotations} counts basic single rotations, so
 * {@code rotations = ll + rr + 2 * (lr + rl)}.
 */
public final class AvlTree extends BinarySearchTree {

    @Override
    public String variantName() {
        return "avl";
    }

    @Override
    public boolean balanced() {
        return true;
    }

    @Override
    protected BstNode fix(BstNode node) {
        int balance = balanceOf(node);
        if (balance > 1) {
            BstNode left = node.left;
            if (balanceOf(left) >= 0) {
                ll++;
                rotations++;
                return rotateRight(node);
            }
            lr++;
            rotations += 2;
            node.left = rotateLeft(left);
            return rotateRight(node);
        }
        if (balance < -1) {
            BstNode right = node.right;
            if (balanceOf(right) <= 0) {
                rr++;
                rotations++;
                return rotateLeft(node);
            }
            rl++;
            rotations += 2;
            node.right = rotateRight(right);
            return rotateLeft(node);
        }
        return node;
    }
}
