/**
 * Day 10 — one node of a binary search tree: a key/value pair, two children
 * and the height of the subtree rooted here (a leaf has height 1).
 */
public final class BstNode {

    String key;
    String value;
    BstNode left;
    BstNode right;
    int height;

    BstNode(String key, String value) {
        this.key = key;
        this.value = value;
        this.height = 1;
    }

    public String key() {
        return key;
    }

    public String value() {
        return value;
    }

    public BstNode left() {
        return left;
    }

    public BstNode right() {
        return right;
    }

    public int height() {
        return height;
    }
}
