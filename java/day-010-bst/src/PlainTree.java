/**
 * Day 10 — an unbalanced binary search tree: heights are maintained per node
 * (so {@code height} and {@code dump} work) but no rotation is ever made.
 */
public final class PlainTree extends BinarySearchTree {

    @Override
    public String variantName() {
        return "plain";
    }

    @Override
    public boolean balanced() {
        return false;
    }
}
