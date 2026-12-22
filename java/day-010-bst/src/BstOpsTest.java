import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;
import java.util.Random;

/**
 * Day 10 — tests for key order, both tree variants, script parsing, the
 * engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out BstOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class BstOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private BstOpsTest() {
        // test runner only
    }

    /** A single assertion block. */
    private interface Check {
        void run() throws Exception;
    }

    /** The outcome of running the CLI in-process. */
    private record CliResult(int status, String out, String err) {
    }

    public static void main(String[] args) throws Exception {
        tempDir = Files.createTempDirectory("bstops-test-");
        keyOrderChecks();
        plainTreeChecks();
        avlTreeChecks();
        parseChecks();
        engineChecks();
        reportChecks();
        cliUsageChecks();
        cliRunChecks();
        cliInputErrorChecks();
        reportResults();
    }

    // -- harness ------------------------------------------------------------

    private static void check(String name, Check body) {
        try {
            body.run();
            passed++;
        } catch (Throwable failure) {
            String message = failure.getMessage();
            failures.add(name + " — " + (message == null ? failure.toString() : message));
        }
    }

    private static void assertEquals(Object expected, Object actual) {
        if (!Objects.equals(expected, actual)) {
            throw new AssertionError("expected <" + expected + "> but was <" + actual + ">");
        }
    }

    private static void assertTrue(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void assertThrows(Class<? extends Throwable> type, String expectedMessage,
            Check body) {
        try {
            body.run();
        } catch (Throwable thrown) {
            if (!type.isInstance(thrown)) {
                throw new AssertionError("expected " + type.getSimpleName() + " but got "
                        + thrown);
            }
            if (expectedMessage != null && !expectedMessage.equals(thrown.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + thrown.getMessage() + ">");
            }
            return;
        }
        throw new AssertionError("expected " + type.getSimpleName() + " to be thrown");
    }

    private static void assertScriptError(Check body, int line, int column, String message) {
        try {
            body.run();
        } catch (ScriptException e) {
            if (e.line() != line || e.column() != column) {
                throw new AssertionError("expected position " + line + ":" + column + " but was "
                        + e.line() + ":" + e.column() + " (" + e.getMessage() + ")");
            }
            if (!message.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + message + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected ScriptException but got " + thrown);
        }
        throw new AssertionError("expected ScriptException to be thrown");
    }

    private static BinarySearchTree tree(String variant, String... pairs) {
        BinarySearchTree tree = Engine.makeTree(variant);
        for (int index = 0; index < pairs.length; index += 2) {
            tree.insert(pairs[index], pairs[index + 1]);
        }
        return tree;
    }

    private static RunResult runScript(String script, String variant) throws Exception {
        List<String> lines = SourceReader.splitLines(SourceReader.decode(
                script.getBytes(StandardCharsets.UTF_8), "test.bst"));
        List<Op> ops = ScriptParser.parse(lines);
        return Engine.execute(ops, variant);
    }

    private static void assertAvlInvariants(BinarySearchTree tree) {
        assertAvlNode(tree.root(), null, null, tree);
        int counted = 0;
        List<BstNode> stack = new ArrayList<>();
        if (tree.root() != null) {
            stack.add(tree.root());
        }
        while (!stack.isEmpty()) {
            BstNode node = stack.remove(stack.size() - 1);
            counted++;
            if (node.left() != null) {
                stack.add(node.left());
            }
            if (node.right() != null) {
                stack.add(node.right());
            }
        }
        assertEquals(tree.size(), counted);
    }

    private static int assertAvlNode(BstNode node, String low, String high,
            BinarySearchTree tree) {
        if (node == null) {
            return 0;
        }
        if (low != null) {
            assertTrue(KeyOrder.compare(low, node.key()) < 0, "BST order violated below low");
        }
        if (high != null) {
            assertTrue(KeyOrder.compare(node.key(), high) < 0, "BST order violated above high");
        }
        int leftHeight = assertAvlNode(node.left(), low, node.key(), tree);
        int rightHeight = assertAvlNode(node.right(), node.key(), high, tree);
        assertEquals(node.height(), 1 + Math.max(leftHeight, rightHeight));
        assertTrue(Math.abs(leftHeight - rightHeight) <= 1, "balance factor out of range");
        return node.height();
    }

    private static List<String> list(String... items) {
        return Arrays.asList(items);
    }

    // -- key order ----------------------------------------------------------

    private static void keyOrderChecks() {
        check("key order ascii", () -> {
            assertEquals(-1, KeyOrder.compare("a", "b"));
            assertEquals(1, KeyOrder.compare("b", "a"));
            assertEquals(0, KeyOrder.compare("a", "a"));
        });
        check("key order prefix first", () -> {
            assertEquals(-1, KeyOrder.compare("ab", "abc"));
            assertEquals(1, KeyOrder.compare("abc", "ab"));
        });
        check("key order code points not utf16", () -> {
            assertEquals(-1, KeyOrder.compare("\uE000", "\uD83D\uDC4B"));
            assertEquals(1, KeyOrder.compare("\uD83D\uDC4B", "\uE000"));
        });
        check("key order korean and emoji", () -> {
            assertEquals(-1, KeyOrder.compare("안녕", "👋"));
            assertEquals(-1, KeyOrder.compare("A", "가"));
            assertEquals(-1, KeyOrder.compare("가", "힣"));
        });
        check("key order empty string first", () -> {
            assertEquals(-1, KeyOrder.compare("", "a"));
            assertEquals(1, KeyOrder.compare("a", ""));
            assertEquals(0, KeyOrder.compare("", ""));
        });
        check("make tree variants", () -> {
            assertEquals("plain", Engine.makeTree("plain").variantName());
            assertEquals("avl", Engine.makeTree("avl").variantName());
            assertThrows(IllegalArgumentException.class, "unknown variant 'splay'",
                    () -> Engine.makeTree("splay"));
        });
    }

    // -- shared tree behaviour ---------------------------------------------

    private static void sharedContractChecks(String variant) {
        check(variant + " new tree is empty", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            assertEquals(null, t.root());
            assertEquals(0, t.size());
            assertEquals(0, t.height());
            assertEquals(0, t.leaves());
            assertEquals(list(), t.keys());
            assertEquals(list(), t.dumpLines());
        });
        check(variant + " insert new returns false", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            assertEquals(false, t.insert("b", "1"));
            assertEquals(1, t.size());
        });
        check(variant + " insert existing overwrites", () -> {
            BinarySearchTree t = tree(variant, "b", "1");
            assertEquals(true, t.insert("b", "2"));
            assertEquals(1, t.size());
            assertEquals("2", t.search("b"));
        });
        check(variant + " search returns value", () -> {
            BinarySearchTree t = tree(variant, "b", "2", "a", "1", "c", "3");
            assertEquals("1", t.search("a"));
            assertEquals("3", t.search("c"));
        });
        check(variant + " search missing raises", () -> assertThrows(TreeException.class,
                "key 'z' not found.", () -> tree(variant, "b", "2").search("z")));
        check(variant + " contains", () -> {
            BinarySearchTree t = tree(variant, "b", "2", "a", "1");
            assertEquals(true, t.contains("a"));
            assertEquals(false, t.contains("z"));
        });
        check(variant + " inorder sorted", () -> {
            BinarySearchTree t = tree(variant, "d", "4", "b", "2", "f", "6", "a", "1");
            assertEquals(list("a", "b", "d", "f"), t.traverse("inorder"));
            assertEquals(list("a", "b", "d", "f"), t.keys());
        });
        check(variant + " preorder", () -> assertEquals(list("b", "a", "c"),
                tree(variant, "b", "2", "a", "1", "c", "3").traverse("preorder")));
        check(variant + " postorder", () -> assertEquals(list("a", "c", "b"),
                tree(variant, "b", "2", "a", "1", "c", "3").traverse("postorder")));
        check(variant + " level order", () -> assertEquals(list("b", "a", "c", "d"),
                tree(variant, "b", "2", "a", "1", "c", "3", "d", "4").traverse("level")));
        check(variant + " empty traversals", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            for (String order : list("inorder", "preorder", "postorder", "level")) {
                assertEquals(list(), t.traverse(order));
            }
        });
        check(variant + " min and max", () -> {
            BinarySearchTree t = tree(variant, "m", "0", "c", "0", "x", "0", "a", "0");
            assertEquals("a", t.minKey());
            assertEquals("x", t.maxKey());
        });
        check(variant + " min empty raises", () -> assertThrows(TreeException.class,
                "tree is empty.", () -> Engine.makeTree(variant).minKey()));
        check(variant + " max empty raises", () -> assertThrows(TreeException.class,
                "tree is empty.", () -> Engine.makeTree(variant).maxKey()));
        check(variant + " predecessor and successor", () -> {
            BinarySearchTree t = tree(variant, "d", "0", "b", "0", "f", "0", "a", "0");
            assertEquals("b", t.predecessor("d"));
            assertEquals("a", t.predecessor("b"));
            assertEquals("f", t.successor("d"));
            assertEquals("d", t.successor("b"));
        });
        check(variant + " predecessor for missing key", () -> {
            BinarySearchTree t = tree(variant, "d", "0", "b", "0", "f", "0");
            assertEquals("d", t.predecessor("e"));
            assertEquals("f", t.successor("e"));
        });
        check(variant + " predecessor of minimum raises", () -> assertThrows(
                TreeException.class, "key 'a' has no predecessor.",
                () -> tree(variant, "b", "0", "a", "0").predecessor("a")));
        check(variant + " successor of maximum raises", () -> assertThrows(
                TreeException.class, "key 'c' has no successor.",
                () -> tree(variant, "b", "0", "c", "0").successor("c")));
        check(variant + " delete leaf", () -> {
            BinarySearchTree t = tree(variant, "b", "2", "a", "1", "c", "3");
            t.delete("a");
            assertEquals(list("b", "c"), t.keys());
            assertEquals(1, t.deletesLeaf());
            assertEquals(2, t.size());
        });
        check(variant + " delete one child", () -> {
            BinarySearchTree t = tree(variant, "b", "2", "a", "1", "c", "3", "d", "4");
            t.delete("c");
            assertEquals(list("a", "b", "d"), t.keys());
            assertEquals(1, t.deletesOneChild());
        });
        check(variant + " delete two children uses successor", () -> {
            BinarySearchTree t = tree(variant, "d", "4", "b", "2", "f", "6", "c", "3",
                    "e", "5", "g", "7");
            t.delete("d");
            assertEquals(list("b", "c", "e", "f", "g"), t.keys());
            assertEquals(false, t.contains("d"));
            assertEquals("5", t.search("e"));
            assertEquals(1, t.deletesTwoChildren());
        });
        check(variant + " delete root with two children", () -> {
            BinarySearchTree t = tree(variant, "b", "2", "a", "1", "c", "3");
            t.delete("b");
            assertEquals(list("a", "c"), t.keys());
            assertEquals(2, t.size());
        });
        check(variant + " delete only node", () -> {
            BinarySearchTree t = tree(variant, "a", "1");
            t.delete("a");
            assertEquals(0, t.size());
            assertEquals(0, t.height());
            assertEquals(list(), t.keys());
        });
        check(variant + " delete missing raises", () -> {
            BinarySearchTree t = tree(variant, "a", "1");
            assertThrows(TreeException.class, "key 'z' not found.", () -> t.delete("z"));
            assertEquals(1, t.size());
        });
        check(variant + " clear keeps statistics", () -> {
            BinarySearchTree t = tree(variant, "b", "2", "a", "1");
            int comparisons = t.comparisons();
            t.clear();
            assertEquals(0, t.size());
            assertEquals(0, t.height());
            assertEquals(list(), t.keys());
            assertEquals(comparisons, t.comparisons());
            assertEquals(false, t.insert("z", "9"));
            assertEquals(list("z"), t.keys());
        });
        check(variant + " between inclusive", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            for (String key : list("5", "2", "8", "1", "3", "7", "9")) {
                t.insert(key, key);
            }
            assertEquals(list("2", "3", "5", "7"), t.between("2", "7"));
            assertEquals(list("5"), t.between("5", "5"));
            assertEquals(list("1", "2", "3", "5", "7", "8", "9"), t.between("1", "9"));
        });
        check(variant + " between empty and inverted", () -> {
            BinarySearchTree t = tree(variant, "c", "0", "a", "0");
            assertEquals(list(), t.between("d", "z"));
            assertEquals(list(), t.between("z", "a"));
            assertEquals(list(), Engine.makeTree(variant).between("a", "z"));
        });
        check(variant + " heights", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            t.insert("b", "0");
            assertEquals(1, t.height());
            t.insert("a", "0");
            assertEquals(2, t.height());
            t.insert("c", "0");
            assertEquals(2, t.height());
        });
        check(variant + " leaves", () -> {
            BinarySearchTree t = tree(variant, "b", "0", "a", "0", "c", "0");
            assertEquals(2, t.leaves());
            t.insert("d", "0");
            assertEquals(2, t.leaves());
        });
        check(variant + " dump shape", () -> assertEquals(
                list("b=2 (h=2, bf=0)", "  a=1 (h=1, bf=0)", "  c=3 (h=1, bf=0)"),
                tree(variant, "b", "2", "a", "1", "c", "3").dumpLines()));
        check(variant + " unicode keys", () -> {
            BinarySearchTree t = tree(variant, "👋", "bye", "안녕", "hi", "a", "x");
            assertEquals(list("a", "안녕", "👋"), t.keys());
            assertEquals("bye", t.search("👋"));
            assertEquals(list("a", "안녕"), t.between("a", "안녕"));
        });
        check(variant + " empty string key and value", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            t.insert("", "");
            t.insert("a", "");
            assertEquals(list("", "a"), t.keys());
            assertEquals("", t.search(""));
            assertEquals("", t.search("a"));
        });
        check(variant + " nul in key and value", () -> {
            BinarySearchTree t = Engine.makeTree(variant);
            t.insert("a\u0000b", "x\u0000y");
            assertEquals("x\u0000y", t.search("a\u0000b"));
            assertEquals(list("a\u0000b"), t.keys());
        });
        check(variant + " comparison counters", () -> {
            BinarySearchTree t = tree(variant, "b", "0", "a", "0", "c", "0");
            assertEquals(2, t.comparisons());
            t.contains("a");
            assertEquals(4, t.comparisons());
            t.delete("b");
            assertEquals(5, t.comparisons());
            assertEquals(1, t.deletes());
        });
        check(variant + " invalid traversal order rejected", () -> assertThrows(
                IllegalArgumentException.class,
                "unknown traversal order 'bfs'",
                () -> tree(variant, "a", "1").traverse("bfs")));
    }

    private static void plainTreeChecks() {
        sharedContractChecks("plain");
        check("plain sorted insert is a chain", () -> {
            BinarySearchTree t = Engine.makeTree("plain");
            for (int i = 1; i <= 10; i++) {
                t.insert(String.format("k%02d", i), "v");
            }
            assertEquals(10, t.height());
            assertEquals(1, t.leaves());
            assertEquals(0, t.rotations());
            assertEquals("k01", t.traverse("preorder").get(0));
            assertEquals("k10", t.traverse("preorder").get(9));
        });
        check("plain never rotates", () -> {
            BinarySearchTree t = tree("plain", "c", "0", "b", "0", "a", "0");
            assertEquals("0", t.search("c"));
            assertEquals(0, t.rotations());
            assertEquals(0, t.ll() + t.rr() + t.lr() + t.rl());
            assertEquals(3, t.height());
        });
        check("plain order after deletes", () -> {
            BinarySearchTree t = tree("plain", "50", "50", "30", "30", "70", "70",
                    "20", "20", "40", "40", "60", "60", "80", "80");
            for (String key : list("20", "30", "50", "70", "80")) {
                t.delete(key);
                List<String> keys = t.keys();
                List<String> sorted = new ArrayList<>(keys);
                sorted.sort(KeyOrder::compare);
                assertEquals(sorted, keys);
            }
            assertEquals(list("40", "60"), t.keys());
        });
        check("plain deep sorted tree is iterative", () -> {
            BinarySearchTree t = Engine.makeTree("plain");
            for (int i = 0; i < 1500; i++) {
                t.insert(String.format("k%04d", i), "v");
            }
            assertEquals(1500, t.height());
            assertEquals(1500, t.keys().size());
            assertEquals(1500, t.dumpLines().size());
            assertEquals(1, t.leaves());
            t.delete("k0000");
            assertEquals(1499, t.size());
            t.clear();
            assertEquals(0, t.size());
        });
        check("plain getters report no rotations", () -> {
            BinarySearchTree t = tree("plain", "c", "0", "b", "0", "a", "0");
            assertEquals(0, t.ll());
            assertEquals(0, t.rr());
            assertEquals(0, t.lr());
            assertEquals(0, t.rl());
            assertEquals(false, t.balanced());
            assertEquals("plain", t.variantName());
        });
    }

    private static void avlTreeChecks() {
        sharedContractChecks("avl");
        check("avl LL rotation", () -> {
            BinarySearchTree t = tree("avl", "30", "c", "20", "b", "10", "a");
            assertEquals(1, t.ll());
            assertEquals(0, t.rr());
            assertEquals(1, t.rotations());
            assertEquals(list("10", "20", "30"), t.keys());
            assertEquals(list("20", "10", "30"), t.traverse("preorder"));
            assertEquals(2, t.height());
        });
        check("avl RR rotation", () -> {
            BinarySearchTree t = tree("avl", "10", "a", "20", "b", "30", "c");
            assertEquals(1, t.rr());
            assertEquals(1, t.rotations());
            assertEquals(list("20", "10", "30"), t.traverse("preorder"));
        });
        check("avl LR rotation", () -> {
            BinarySearchTree t = tree("avl", "30", "c", "10", "a", "20", "b");
            assertEquals(1, t.lr());
            assertEquals(2, t.rotations());
            assertEquals(list("20", "10", "30"), t.traverse("preorder"));
        });
        check("avl RL rotation", () -> {
            BinarySearchTree t = tree("avl", "10", "a", "30", "c", "20", "b");
            assertEquals(1, t.rl());
            assertEquals(2, t.rotations());
            assertEquals(list("20", "10", "30"), t.traverse("preorder"));
        });
        check("avl rotation total formula", () -> {
            BinarySearchTree t = tree("avl", "30", "c", "10", "a", "20", "b");
            t.insert("40", "d");
            t.insert("50", "e");
            assertEquals(t.ll() + t.rr() + 2 * (t.lr() + t.rl()), t.rotations());
        });
        check("avl sorted insert height logarithmic", () -> {
            BinarySearchTree t = Engine.makeTree("avl");
            for (int i = 1; i <= 64; i++) {
                t.insert(String.format("k%02d", i), "v");
            }
            assertEquals(64, t.size());
            assertEquals(7, t.height());
            assertEquals(64, t.keys().size());
            assertEquals("k01", t.keys().get(0));
            assertEquals("k64", t.keys().get(63));
            assertEquals(t.ll() + t.rr() + 2 * (t.lr() + t.rl()), t.rotations());
            assertAvlInvariants(t);
        });
        check("avl reverse sorted insert", () -> {
            BinarySearchTree t = Engine.makeTree("avl");
            for (int i = 64; i >= 1; i--) {
                t.insert(String.format("k%02d", i), "v");
            }
            assertEquals(7, t.height());
            assertAvlInvariants(t);
        });
        check("avl delete leaf rotates LL", () -> {
            BinarySearchTree t = tree("avl", "30", "c", "20", "b", "10", "a", "40", "d");
            t.delete("40");
            assertEquals(list("20", "10", "30"), t.traverse("preorder"));
            assertEquals(1, t.ll());
            assertEquals(2, t.height());
            assertAvlInvariants(t);
        });
        check("avl delete one child stays balanced", () -> {
            BinarySearchTree t = tree("avl", "40", "d", "20", "b", "60", "f", "10", "a",
                    "30", "c");
            t.delete("60");
            assertEquals(3, t.height());
            assertAvlInvariants(t);
            assertEquals(list("10", "20", "30", "40"), t.keys());
        });
        check("avl delete two children stays balanced", () -> {
            BinarySearchTree t = Engine.makeTree("avl");
            for (String key : list("50", "25", "75", "10", "37", "62", "87", "5", "15",
                    "30", "45")) {
                t.insert(key, key);
            }
            t.delete("50");
            assertEquals(1, t.deletesTwoChildren());
            assertEquals(list("10", "15", "25", "30", "37", "45", "5", "62", "75", "87"),
                    t.keys());
            assertAvlInvariants(t);
        });
        check("avl delete LR and RL rotations", () -> {
            // RL on delete: right subtree becomes left-heavy after a delete.
            BinarySearchTree t = tree("avl", "10", "a", "30", "c", "20", "b", "40", "d",
                    "35", "e", "50", "f");
            t.delete("40");
            assertAvlInvariants(t);
            assertEquals(list("10", "20", "30", "35", "50"), t.keys());
        });
        check("avl random operations keep invariants", () -> {
            Random generator = new Random(1010);
            BinarySearchTree t = Engine.makeTree("avl");
            List<String> reference = new ArrayList<>();
            for (int step = 0; step < 400; step++) {
                String key = Integer.toString(generator.nextInt(61));
                int action = generator.nextInt(3);
                if (action == 0) {
                    String value = "v" + generator.nextInt(1000);
                    boolean replaced = t.insert(key, value);
                    int position = 0;
                    while (position < reference.size()
                            && KeyOrder.compare(reference.get(position), key) < 0) {
                        position++;
                    }
                    boolean exists = position < reference.size()
                            && KeyOrder.compare(reference.get(position), key) == 0;
                    assertEquals(exists, replaced);
                    if (!exists) {
                        reference.add(position, key);
                    }
                } else if (action == 1 && !reference.isEmpty()) {
                    String choice = reference.remove(generator.nextInt(reference.size()));
                    t.delete(choice);
                } else {
                    assertEquals(reference.contains(key), t.contains(key));
                }
                assertEquals(reference.size(), t.size());
                assertEquals(reference, t.keys());
                assertAvlInvariants(t);
            }
            assertEquals(t.deletes(), t.deletesLeaf() + t.deletesOneChild()
                    + t.deletesTwoChildren());
        });
        check("avl getters report rotations", () -> {
            BinarySearchTree t = tree("avl", "c", "0", "b", "0", "a", "0");
            assertEquals(true, t.balanced());
            assertEquals("avl", t.variantName());
            assertEquals(1, t.ll());
            assertEquals(0, t.rr());
            assertEquals(0, t.lr());
            assertEquals(0, t.rl());
        });
    }

    // -- parser -------------------------------------------------------------

    private static void parseChecks() {
        check("decode plain ascii", () -> assertEquals("insert a 1\n",
                SourceReader.decode("insert a 1\n".getBytes(StandardCharsets.UTF_8), "x")));
        check("decode korean emoji", () -> {
            String text = "insert 안녕 세상\ninsert 👋 반가워\n";
            assertEquals(text, SourceReader.decode(text.getBytes(StandardCharsets.UTF_8), "x"));
        });
        check("decode drops one BOM", () -> assertEquals("dump\n",
                SourceReader.decode(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                        'd', 'u', 'm', 'p', '\n'}, "x")));
        check("decode keeps second BOM", () -> assertEquals("\uFEFFdump\n",
                SourceReader.decode(new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                        (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'd', 'u', 'm', 'p', '\n'}, "x")));
        check("decode BOM only", () -> assertEquals("", SourceReader.decode(
                new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF}, "x")));
        check("decode invalid offset zero", () -> assertThrows(InputException.class,
                "'script.bst' is not valid UTF-8 (byte offset 0).",
                () -> SourceReader.decode(new byte[] {(byte) 0xFF, '\n'}, "script.bst")));
        check("decode invalid offset after korean", () -> {
            byte[] prefix = "insert 안녕 세상\n".getBytes(StandardCharsets.UTF_8);
            byte[] data = new byte[prefix.length + 2];
            System.arraycopy(prefix, 0, data, 0, prefix.length);
            data[prefix.length] = (byte) 0x80;
            data[prefix.length + 1] = '\n';
            assertThrows(InputException.class,
                    "'<stdin>' is not valid UTF-8 (byte offset " + prefix.length + ").",
                    () -> SourceReader.decode(data, "<stdin>"));
        });
        check("decode rejects malformed sequences", () -> {
            for (byte[] data : new byte[][] {{(byte) 0xEA, (byte) 0xB0},
                    {(byte) 0xC0, (byte) 0xAF}, {(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                    {(byte) 0xF4, (byte) 0x90, (byte) 0x80, (byte) 0x80},
                    {(byte) 0xC3, 0x28}}) {
                assertThrows(InputException.class, null, () -> SourceReader.decode(data, "x"));
            }
        });
        check("decode keeps nul byte", () -> assertEquals("insert a\u0000b v\n",
                SourceReader.decode(new byte[] {'i', 'n', 's', 'e', 'r', 't', ' ', 'a', 0,
                        'b', ' ', 'v', '\n'}, "x")));
        check("split LF", () -> assertEquals(list("a", "b"),
                SourceReader.splitLines("a\nb\n")));
        check("split CRLF", () -> assertEquals(list("a", "b"),
                SourceReader.splitLines("a\r\nb\r\n")));
        check("split bare CR", () -> assertEquals(list("a", "b"),
                SourceReader.splitLines("a\rb\r")));
        check("split mixed endings", () -> assertEquals(list("a", "b", "c", "d"),
                SourceReader.splitLines("a\r\nb\rc\nd")));
        check("split empty", () -> assertEquals(list(), SourceReader.splitLines("")));
        check("split only newlines", () -> assertEquals(list("", "", ""),
                SourceReader.splitLines("\n\r\n\r")));
        check("parse blank and comments", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   \t ", 2));
            assertEquals(null, ScriptParser.parseLine("# comment", 3));
            assertEquals(null, ScriptParser.parseLine("   # indented", 4));
        });
        check("parse insert with tabs", () -> {
            Op op = ScriptParser.parseLine("\t insert\tkey\tvalue ", 1);
            assertEquals("insert", op.kind());
            assertEquals(1, op.line());
            assertEquals(3, op.column());
            assertEquals("key", op.key());
            assertEquals("value", op.value());
        });
        check("parse zero-argument commands", () -> {
            for (String command : list("min", "max", "height", "size", "empty", "clear",
                    "dump")) {
                Op op = ScriptParser.parseLine(command, 7);
                assertEquals(command, op.kind());
                assertEquals(7, op.line());
                assertEquals(1, op.column());
                assertEquals(null, op.key());
                assertEquals(null, op.value());
            }
        });
        check("parse one-argument commands", () -> {
            for (String command : list("search", "contains", "delete", "predecessor",
                    "successor")) {
                Op op = ScriptParser.parseLine(command + " k1", 2);
                assertEquals(command, op.kind());
                assertEquals("k1", op.key());
                assertEquals(null, op.value());
            }
        });
        check("parse traversal orders", () -> {
            for (String order : list("inorder", "preorder", "postorder", "level")) {
                Op op = ScriptParser.parseLine("traversal " + order, 1);
                assertEquals("traversal", op.kind());
                assertEquals(order, op.key());
            }
        });
        check("parse invalid traversal order", () -> assertScriptError(
                () -> ScriptParser.parseLine("  traversal sideways", 4), 4, 13,
                "invalid traversal order 'sideways': expected inorder, preorder, postorder or level."));
        check("parse traversal extra argument beats order check", () -> assertScriptError(
                () -> ScriptParser.parseLine("traversal sideways extra", 1), 1, 20,
                "unexpected argument 'extra'."));
        check("parse between", () -> {
            Op op = ScriptParser.parseLine("between a z", 1);
            assertEquals("between", op.kind());
            assertEquals("a", op.key());
            assertEquals("z", op.value());
        });
        check("parse hash inside token", () -> {
            Op op = ScriptParser.parseLine("insert #tag a#b", 1);
            assertEquals("#tag", op.key());
            assertEquals("a#b", op.value());
        });
        check("parse unknown command position", () -> assertScriptError(
                () -> ScriptParser.parseLine("  bogus a", 3), 3, 3, "unknown command 'bogus'."));
        check("parse unknown korean command column", () -> assertScriptError(
                () -> ScriptParser.parseLine("   한글명령 a", 1), 1, 4,
                "unknown command '한글명령'."));
        check("parse insert missing two arguments", () -> assertScriptError(
                () -> ScriptParser.parseLine("  insert", 2), 2, 9,
                "insert requires two arguments."));
        check("parse between missing one of two", () -> assertScriptError(
                () -> ScriptParser.parseLine("between a", 1), 1, 8,
                "between requires two arguments."));
        check("parse one-argument command missing argument", () -> {
            for (String command : list("search", "contains", "delete", "predecessor",
                    "successor")) {
                assertScriptError(() -> ScriptParser.parseLine(command + "   ", 5), 5,
                        1 + command.length(), command + " requires an argument.");
            }
        });
        check("parse traversal missing order", () -> assertScriptError(
                () -> ScriptParser.parseLine("traversal", 1), 1, 10,
                "traversal requires an argument."));
        check("parse extra argument column", () -> assertScriptError(
                () -> ScriptParser.parseLine("insert a b c", 1), 1, 12,
                "unexpected argument 'c'."));
        check("parse extra argument after korean", () -> assertScriptError(
                () -> ScriptParser.parseLine("insert 가나 다라 마바", 1), 1, 14,
                "unexpected argument '마바'."));
        check("parse extra argument on zero-argument command", () -> assertScriptError(
                () -> ScriptParser.parseLine("size  x", 1), 1, 7,
                "unexpected argument 'x'."));
        check("parse script skips blanks and comments", () -> {
            List<Op> ops = ScriptParser.parse(list("# hi", "insert b 2", "", "  ",
                    "insert a 1", "size"));
            assertEquals(3, ops.size());
            assertEquals(2, ops.get(0).line());
            assertEquals(5, ops.get(1).line());
            assertEquals(6, ops.get(2).line());
        });
        check("parse script stops at first error", () -> assertScriptError(
                () -> ScriptParser.parse(list("size", "bogus", "also bogus")), 2, 1,
                "unknown command 'bogus'."));
        check("parse script empty source", () -> assertEquals(list(),
                ScriptParser.parse(list())));
        check("parse script line numbers include comments", () -> assertScriptError(
                () -> ScriptParser.parse(list("# 1", "", "size", "  badcmd")), 4, 3,
                "unknown command 'badcmd'."));
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("engine empty script", () -> {
            RunResult r = runScript("", "plain");
            assertEquals("", r.output());
            assertEquals(0, r.nodes());
            assertEquals(0, r.operations());
            assertEquals(list(), r.keys());
        });
        check("engine basic output sequence", () -> {
            RunResult r = runScript("""
                    insert 50 fifty
                    insert 30 thirty
                    insert 70 seventy
                    size
                    height
                    empty
                    contains 30
                    contains 40
                    search 70
                    min
                    max
                    predecessor 50
                    successor 50
                    traversal inorder
                    traversal preorder
                    traversal postorder
                    traversal level
                    between 30 70
                    """, "plain");
            assertEquals("3\n2\nfalse\ntrue\nfalse\nseventy\n30\n70\n30\n70\n"
                    + "[30, 50, 70]\n[50, 30, 70]\n[30, 70, 50]\n[50, 30, 70]\n"
                    + "[30, 50, 70]\n", r.output());
        });
        check("engine empty tree and clear output", () -> {
            RunResult r = runScript("empty\nsize\nheight\ntraversal inorder\nclear\nempty\n",
                    "plain");
            assertEquals("true\n0\n0\n[]\ntrue\n", r.output());
        });
        check("engine insert overwrites", () -> {
            RunResult r = runScript("insert a 1\ninsert b 2\ninsert a 9\nsearch a\nsize\n",
                    "plain");
            assertEquals("9\n2\n", r.output());
            assertEquals(3, r.inserts());
            assertEquals(1, r.overwrites());
            assertEquals(1, r.lookups());
        });
        check("engine delete cases tracked", () -> {
            RunResult r = runScript("""
                    insert 50 fifty
                    insert 30 thirty
                    insert 70 seventy
                    insert 20 twenty
                    insert 40 forty
                    insert 60 sixty
                    delete 20
                    delete 60
                    delete 30
                    insert 35 thirtyfive
                    delete 50
                    size
                    traversal inorder
                    """, "plain");
            assertEquals(4, r.deletes());
            assertEquals(2, r.deletesLeaf());
            assertEquals(1, r.deletesOneChild());
            assertEquals(1, r.deletesTwoChildren());
            assertEquals(3, r.nodes());
            assertEquals("3\n[35, 40, 70]\n", r.output());
        });
        check("engine clear keeps peak and counters", () -> {
            RunResult r = runScript("insert a 1\ninsert b 2\nclear\nsize\nheight\n"
                    + "insert c 3\nsize\n", "plain");
            assertEquals("0\n0\n1\n", r.output());
            assertEquals(1, r.nodes());
            assertEquals(2, r.peakNodes());
            assertEquals(list("c"), r.keys());
        });
        check("engine dump lines", () -> {
            RunResult r = runScript("insert b 2\ninsert a 1\ninsert c 3\ndump\nclear\ndump\n",
                    "plain");
            assertEquals("b=2 (h=2, bf=0)\n  a=1 (h=1, bf=0)\n  c=3 (h=1, bf=0)\n",
                    r.output());
        });
        check("engine unicode key order", () -> {
            RunResult r = runScript("insert 👋 w\ninsert 안녕 h\ninsert a x\n"
                    + "insert \uE000 p\ntraversal inorder\nbetween 안녕 👋\n", "plain");
            assertEquals("[a, 안녕, \uE000, 👋]\n[안녕, \uE000, 👋]\n", r.output());
        });
        check("engine between inverted bounds", () -> {
            RunResult r = runScript("insert b 2\ninsert a 1\nbetween z a\n", "plain");
            assertEquals("[]\n", r.output());
        });
        check("engine operations and peaks", () -> {
            RunResult r = runScript("insert a 1\ninsert b 2\ninsert c 3\ndelete b\n"
                    + "contains c\n", "plain");
            assertEquals(5, r.operations());
            assertEquals(3, r.peakNodes());
            assertEquals(1, r.lookups());
        });
        check("engine plain has no rotation numbers", () -> {
            RunResult r = runScript("insert c 3\ninsert b 2\ninsert a 1\n", "plain");
            assertEquals("plain", r.variant());
            assertEquals(null, r.rotations());
            assertEquals(null, r.ll());
            assertEquals(null, r.rr());
            assertEquals(null, r.lr());
            assertEquals(null, r.rl());
        });
        check("engine avl reports rotations", () -> {
            RunResult r = runScript("insert c 3\ninsert b 2\ninsert a 1\ntraversal preorder\n",
                    "avl");
            assertEquals("avl", r.variant());
            assertEquals(1, r.ll());
            assertEquals(0, r.rr());
            assertEquals(0, r.lr());
            assertEquals(0, r.rl());
            assertEquals(1, r.rotations());
            assertEquals("[b, a, c]\n", r.output());
        });
        check("engine avl rotation total formula", () -> {
            RunResult r = runScript("insert 30 c\ninsert 20 b\ninsert 10 a\ninsert 40 d\n"
                    + "insert 50 e\ninsert 25 f\ninsert 22 g\n", "avl");
            assertTrue(r.ll() >= 1, "expected an LL rotation");
            assertTrue(r.rr() >= 1, "expected an RR rotation");
            assertEquals(r.ll() + r.rr() + 2 * (r.lr() + r.rl()), r.rotations());
        });
        check("engine exact comparisons", () -> {
            RunResult r = runScript("insert b 2\ninsert a 1\ninsert c 3\ncontains a\n"
                    + "contains z\n", "plain");
            assertEquals(6, r.comparisons());
        });
        check("engine keys and formatKeys", () -> {
            RunResult r = runScript("insert b 1\ninsert a 2\ninsert 👋 3\n", "plain");
            assertEquals(list("a", "b", "👋"), r.keys());
            assertEquals("[a, b, 👋]", Engine.formatKeys(r.keys()));
        });
        check("engine search missing error", () -> {
            for (String variant : list("plain", "avl")) {
                assertScriptError(() -> runScript("insert a 1\n  search ghost\n", variant),
                        2, 3, "key 'ghost' not found.");
            }
        });
        check("engine delete missing error", () -> {
            for (String variant : list("plain", "avl")) {
                assertScriptError(() -> runScript("delete ghost\n", variant), 1, 1,
                        "key 'ghost' not found.");
            }
        });
        check("engine min and max empty error", () -> {
            for (String command : list("min", "max")) {
                for (String variant : list("plain", "avl")) {
                    assertScriptError(() -> runScript(command + "\n", variant), 1, 1,
                            "tree is empty.");
                }
            }
        });
        check("engine min after clear error", () -> assertScriptError(
                () -> runScript("insert a 1\nclear\nmax\n", "avl"), 3, 1, "tree is empty."));
        check("engine predecessor of minimum error", () -> assertScriptError(
                () -> runScript("insert b 1\ninsert a 2\npredecessor a\n", "plain"), 3, 1,
                "key 'a' has no predecessor."));
        check("engine successor of maximum error", () -> assertScriptError(
                () -> runScript("insert b 1\ninsert c 2\nsuccessor c\n", "avl"), 3, 1,
                "key 'c' has no successor."));
        check("engine predecessor on empty tree error", () -> assertScriptError(
                () -> runScript("predecessor x\n", "plain"), 1, 1,
                "key 'x' has no predecessor."));
        check("engine korean key in error", () -> assertScriptError(
                () -> runScript("insert 안녕 세상\n\t search 없는키\n", "avl"), 2, 3,
                "key '없는키' not found."));
        check("engine syntax error beats earlier runtime error", () -> assertScriptError(
                () -> runScript("search z\nbogus\n", "plain"), 2, 1,
                "unknown command 'bogus'."));
        check("engine traversal order is parse-time error", () -> assertScriptError(
                () -> ScriptParser.parse(list("traversal sideways")), 1, 11,
                "invalid traversal order 'sideways': expected inorder, preorder, postorder or level."));
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("report key width is twenty", () -> assertEquals(20, Report.KEY_WIDTH));
        check("report plain stats row order", () -> {
            RunResult r = runScript("insert b 2\ninsert a 1\ninsert c 3\nsearch a\n"
                    + "delete b\n", "plain");
            String text = Report.renderStats(r);
            String[] lines = text.split("\n");
            String[] expected = {"variant", "nodes", "peakNodes", "height", "leaves",
                    "operations", "inserts", "overwrites", "deletes", "deletesLeaf",
                    "deletesOneChild", "deletesTwoChildren", "lookups", "comparisons",
                    "rotations", "ll", "rr", "lr", "rl", "keys"};
            assertEquals(20, lines.length);
            for (int index = 0; index < expected.length; index++) {
                assertEquals(expected[index], lines[index].substring(0, 20).trim());
            }
            assertTrue(text.endsWith("\n"), "stats must end with newline");
        });
        check("report alignment", () -> {
            String text = Report.renderStats(runScript("insert a 1\n", "avl"));
            for (String line : text.split("\n")) {
                assertEquals("  ", line.substring(20, 22));
            }
        });
        check("report plain rotation rows are dashes", () -> {
            String text = Report.renderStats(runScript("insert c 3\ninsert b 2\n"
                    + "insert a 1\n", "plain"));
            for (String name : list("rotations", "ll", "rr", "lr", "rl")) {
                String value = null;
                for (String line : text.split("\n")) {
                    if (line.startsWith(name + " ")) {
                        value = line.substring(20).trim();
                    }
                }
                assertEquals("-", value);
            }
        });
        check("report avl rotation rows are numbers", () -> {
            RunResult r = runScript("insert c 3\ninsert b 2\ninsert a 1\n", "avl");
            String text = Report.renderStats(r);
            String[][] expected = {{"variant", "avl"}, {"rotations", "1"}, {"ll", "1"},
                    {"rr", "0"}, {"lr", "0"}, {"rl", "0"}, {"keys", "[a, b, c]"}};
            for (String[] pair : expected) {
                String value = null;
                for (String line : text.split("\n")) {
                    if (line.startsWith(pair[0] + " ") || line.startsWith(pair[0] + "  ")) {
                        value = line.substring(20).trim();
                    }
                }
                assertEquals(pair[1], value);
            }
        });
        check("report stats values match result", () -> {
            RunResult r = runScript("""
                    insert 30 c
                    insert 20 b
                    insert 10 a
                    insert 40 d
                    insert 50 e
                    insert 20 B
                    search 30
                    delete 10
                    between 20 50
                    """, "avl");
            String text = Report.renderStats(r);
            String[][] expected = {{"nodes", "" + r.nodes()}, {"peakNodes", "" + r.peakNodes()},
                    {"height", "" + r.height()}, {"leaves", "" + r.leaves()},
                    {"operations", "" + r.operations()}, {"inserts", "" + r.inserts()},
                    {"overwrites", "1"}, {"deletes", "1"}, {"deletesLeaf", "1"},
                    {"deletesOneChild", "0"}, {"deletesTwoChildren", "0"}, {"lookups", "1"},
                    {"comparisons", "" + r.comparisons()}, {"keys", "[20, 30, 40, 50]"}};
            for (String[] pair : expected) {
                String value = null;
                for (String line : text.split("\n")) {
                    if (line.startsWith(pair[0] + " ")) {
                        value = line.substring(20).trim();
                    }
                }
                assertEquals(pair[1], value);
            }
        });
        check("report empty tree stats", () -> {
            String text = Report.renderStats(runScript("", "avl"));
            assertTrue(text.contains("nodes                 0\n"), "nodes zero");
            assertTrue(text.contains("keys                  []\n"), "keys empty");
        });
        check("report plain json structure", () -> {
            RunResult r = runScript("insert b 2\ninsert a 1\ninsert c 3\nsearch a\n"
                    + "delete b\n", "plain");
            String text = Report.renderJson(r);
            assertTrue(text.startsWith("{\n"), "json opens object");
            assertTrue(text.endsWith("}\n"), "json ends newline");
            assertTrue(text.contains("  \"variant\": \"plain\",\n"), "variant field");
            assertTrue(text.contains("  \"nodes\": 2,\n"), "nodes field");
            assertTrue(text.contains("  \"peakNodes\": 3,\n"), "peakNodes field");
            assertTrue(text.contains("  \"height\": 2,\n"), "height field");
            assertTrue(text.contains("  \"leaves\": 1,\n"), "leaves field");
            assertTrue(text.contains("  \"operations\": 5,\n"), "operations field");
            assertTrue(text.contains("  \"inserts\": 3,\n"), "inserts field");
            assertTrue(text.contains("  \"overwrites\": 0,\n"), "overwrites field");
            assertTrue(text.contains("  \"deletes\": 1,\n"), "deletes field");
            assertTrue(text.contains("  \"deletesLeaf\": 0,\n"), "deletesLeaf field");
            assertTrue(text.contains("  \"deletesOneChild\": 0,\n"), "deletesOneChild field");
            assertTrue(text.contains("  \"deletesTwoChildren\": 1,\n"), "deletesTwoChildren field");
            assertTrue(text.contains("  \"lookups\": 1,\n"), "lookups field");
            assertTrue(text.contains("  \"rotations\": null,\n"), "rotations null");
            assertTrue(text.contains("  \"ll\": null,\n"), "ll null");
            assertTrue(text.contains("  \"rr\": null,\n"), "rr null");
            assertTrue(text.contains("  \"lr\": null,\n"), "lr null");
            assertTrue(text.contains("  \"rl\": null,\n"), "rl null");
            assertTrue(text.contains("  \"keys\": [\"a\", \"c\"]\n"), "keys line");
        });
        check("report avl json rotation numbers", () -> {
            String text = Report.renderJson(runScript("insert c 3\ninsert b 2\n"
                    + "insert a 1\n", "avl"));
            assertTrue(text.contains("  \"variant\": \"avl\",\n"), "variant avl");
            assertTrue(text.contains("  \"rotations\": 1,\n"), "rotations 1");
            assertTrue(text.contains("  \"ll\": 1,\n"), "ll 1");
            assertTrue(text.contains("  \"rr\": 0,\n"), "rr 0");
            assertTrue(text.contains("  \"lr\": 0,\n"), "lr 0");
            assertTrue(text.contains("  \"rl\": 0,\n"), "rl 0");
        });
        check("report json keys one line and readable unicode", () -> {
            String text = Report.renderJson(runScript("insert b 2\ninsert a 1\n"
                    + "insert 👋 3\n", "plain"));
            assertTrue(text.contains("  \"keys\": [\"a\", \"b\", \"👋\"]\n"), "keys line");
            assertTrue(!text.contains("\\uc548"), "no escaped unicode");
        });
        check("report json empty keys", () -> assertTrue(Report.renderJson(runScript("",
                "plain")).contains("  \"keys\": []\n"), "empty array"));
        check("report json quote escapes", () -> {
            assertEquals("\"plain\"", Report.jsonQuote("plain"));
            assertEquals("\"a\\\"b\"", Report.jsonQuote("a\"b"));
            assertEquals("\"a\\\\b\"", Report.jsonQuote("a\\b"));
            assertEquals("\"a\\nb\\tc\\r\"", Report.jsonQuote("a\nb\tc\r"));
            assertEquals("\"\\b\\f\"", Report.jsonQuote("\b\f"));
            assertEquals("\"\\u0000\\u0001\\u001f\"", Report.jsonQuote("\u0000\u0001\u001f"));
            assertEquals("\"안녕👋\"", Report.jsonQuote("안녕👋"));
        });
        check("report json field order", () -> {
            String text = Report.renderJson(runScript("", "avl"));
            String[] names = {"variant", "nodes", "peakNodes", "height", "leaves",
                    "operations", "inserts", "overwrites", "deletes", "deletesLeaf",
                    "deletesOneChild", "deletesTwoChildren", "lookups", "comparisons",
                    "rotations", "ll", "rr", "lr", "rl", "keys"};
            int previous = -1;
            for (String name : names) {
                int position = text.indexOf("  \"" + name + "\"");
                assertTrue(position > previous, "field " + name + " out of order");
                previous = position;
            }
        });
    }

    // -- CLI usage ----------------------------------------------------------

    private static void cliUsageChecks() {
        check("cli defaults", () -> {
            Cli.Options o = Cli.parseArgs(new String[] {});
            assertEquals("-", o.file());
            assertEquals("plain", o.variant());
            assertEquals(false, o.asJson());
            assertEquals(false, o.asStats());
            assertEquals(false, o.wantHelp());
        });
        check("cli variant forms", () -> {
            assertEquals("avl", Cli.parseArgs(new String[] {"--variant", "avl"}).variant());
            assertEquals("avl", Cli.parseArgs(new String[] {"--variant=avl"}).variant());
            assertEquals("avl", Cli.parseArgs(new String[] {"-v", "avl"}).variant());
        });
        check("cli options after file", () -> {
            Cli.Options o = Cli.parseArgs(new String[] {"script.bst", "--stats",
                    "--variant=avl"});
            assertEquals("script.bst", o.file());
            assertEquals("avl", o.variant());
            assertEquals(true, o.asStats());
        });
        check("cli double dash ends options", () -> {
            Cli.Options o = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", o.file());
            assertEquals(false, o.asStats());
        });
        check("cli dash is stdin", () -> assertEquals("-",
                Cli.parseArgs(new String[] {"-"}).file()));
        check("cli help wins over validation", () -> assertEquals(true,
                Cli.parseArgs(new String[] {"--variant", "nope", "--help", "a", "b"}).wantHelp()));
        check("cli unknown long option", () -> assertThrows(Cli.UsageException.class,
                "unknown option '--bogus'.", () -> Cli.parseArgs(new String[] {"--bogus"})));
        check("cli unknown short option", () -> assertThrows(Cli.UsageException.class,
                "unknown option '-x'.", () -> Cli.parseArgs(new String[] {"-x"})));
        check("cli variant missing value", () -> {
            for (String flag : list("-v", "--variant")) {
                assertThrows(Cli.UsageException.class, "option '" + flag + "' requires a value.",
                        () -> Cli.parseArgs(new String[] {flag}));
            }
        });
        check("cli invalid variant", () -> assertThrows(Cli.UsageException.class,
                "invalid variant 'splay': expected 'plain' or 'avl'.",
                () -> Cli.parseArgs(new String[] {"--variant", "splay"})));
        check("cli invalid variant case", () -> assertThrows(Cli.UsageException.class,
                "invalid variant 'AVL': expected 'plain' or 'avl'.",
                () -> Cli.parseArgs(new String[] {"--variant", "AVL"})));
        check("cli empty variant equals", () -> assertThrows(Cli.UsageException.class,
                "invalid variant '': expected 'plain' or 'avl'.",
                () -> Cli.parseArgs(new String[] {"--variant="})));
        check("cli too many files", () -> assertThrows(Cli.UsageException.class,
                "expected at most one input file, got 3.",
                () -> Cli.parseArgs(new String[] {"a.bst", "b.bst", "c.bst"})));
        check("cli json stats conflict", () -> assertThrows(Cli.UsageException.class,
                "options '--json' and '--stats' cannot be used together.",
                () -> Cli.parseArgs(new String[] {"--json", "--stats"})));
        check("cli last variant wins", () -> assertEquals("plain",
                Cli.parseArgs(new String[] {"-v", "avl", "-v", "plain"}).variant()));
        check("cli usage constant shape", () -> {
            assertTrue(Cli.USAGE.startsWith("Usage: bstops [options] [FILE]\n"), "starts");
            assertTrue(Cli.USAGE.contains("  -v, --variant NAME  tree variant: plain (default) or avl\n"),
                    "variant option");
            assertEquals(Cli.USAGE, helperUsage());
        });
        check("cli help output and status", () -> {
            for (String flag : list("-h", "--help")) {
                CliResult r = runCli(new String[] {flag}, "");
                assertEquals(0, r.status());
                assertEquals(Cli.USAGE, r.out());
                assertEquals("", r.err());
            }
        });
        check("cli usage error message and status", () -> {
            CliResult r = runCli(new String[] {"--bogus"}, "");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'bstops --help' for more information.\n", r.err());
        });
        check("cli invalid variant usage error", () -> {
            CliResult r = runCli(new String[] {"--variant", "tree"}, "");
            assertEquals(2, r.status());
            assertEquals("Error: invalid variant 'tree': expected 'plain' or 'avl'.\n"
                    + "Try 'bstops --help' for more information.\n", r.err());
        });
    }

    private static String helperUsage() {
        return "Usage: bstops [options] [FILE]\n\n"
                + "Run a binary search tree operation script against a binary search tree built\n"
                + "from scratch: an unbalanced plain BST or a self-balancing AVL tree. FILE may\n"
                + "be '-' or omitted for standard input.\n\n"
                + "Options:\n"
                + "  -v, --variant NAME  tree variant: plain (default) or avl\n"
                + "      --stats         print a statistics summary instead of operation output\n"
                + "      --json          print the statistics as JSON instead of operation output\n"
                + "  -h, --help          show this help and exit\n\n"
                + "Commands: insert K V, search K, contains K, delete K, min, max,\n"
                + "predecessor K, successor K, height, size, empty, clear,\n"
                + "traversal inorder|preorder|postorder|level, between LO HI, dump.\n"
                + "Lines whose first non-blank character is '#' are comments.\n\n"
                + "Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.\n";
    }

    private static CliResult runCli(String[] args, String stdin) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err,
                new ByteArrayInputStream(stdin.getBytes(StandardCharsets.UTF_8)));
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static CliResult runCli(String[] args, byte[] stdin) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err, new ByteArrayInputStream(stdin));
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static Path writeFile(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path;
    }

    private static Path writeFile(String name, String data) throws IOException {
        return writeFile(name, data.getBytes(StandardCharsets.UTF_8));
    }

    // -- CLI runs -----------------------------------------------------------

    private static void cliRunChecks() throws Exception {
        check("cli basic file run", () -> {
            Path path = writeFile("basic.bst", "insert b 2\ninsert a 1\nsearch b\nsize\n");
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(0, r.status());
            assertEquals("2\n2\n", r.out());
            assertEquals("", r.err());
        });
        check("cli avl file run", () -> {
            Path path = writeFile("rot.bst",
                    "insert c 3\ninsert b 2\ninsert a 1\ntraversal preorder\n");
            CliResult avl = runCli(new String[] {"--variant", "avl", path.toString()}, "");
            assertEquals(0, avl.status());
            assertEquals("[b, a, c]\n", avl.out());
            CliResult plain = runCli(new String[] {"--variant=plain", path.toString()}, "");
            assertEquals("[c, b, a]\n", plain.out());
        });
        check("cli stdin default and dash", () -> {
            String data = "insert x 9\nsearch x\n";
            for (String[] args : new String[][] {{}, {"-"}}) {
                CliResult r = runCli(args, data);
                assertEquals(0, r.status());
                assertEquals("9\n", r.out());
                assertEquals("", r.err());
            }
        });
        check("cli options after file", () -> {
            Path path = writeFile("opts.bst", "insert a 1\n");
            CliResult r = runCli(new String[] {path.toString(), "--stats"}, "");
            assertEquals(0, r.status());
            assertTrue(r.out().startsWith("variant               plain\n"), "plain stats");
        });
        check("cli crlf cr bom input", () -> {
            byte[] data = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                    'i', 'n', 's', 'e', 'r', 't', ' ', 'b', ' ', '2', '\r', '\n',
                    'i', 'n', 's', 'e', 'r', 't', ' ', 'a', ' ', '1', '\r',
                    's', 'i', 'z', 'e', '\n'};
            Path path = writeFile("eol.bst", data);
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(0, r.status());
            assertEquals("2\n", r.out());
            assertEquals("", r.err());
        });
        check("cli script error format", () -> {
            Path path = writeFile("err.bst", "insert a 1\n  search nope\n");
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: " + path + ": line 2, column 3: key 'nope' not found.\n",
                    r.err());
        });
        check("cli script error names stdin", () -> {
            CliResult r = runCli(new String[] {}, "delete ghost\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 1, column 1: key 'ghost' not found.\n", r.err());
        });
        check("cli syntax error beats runtime error", () -> {
            CliResult r = runCli(new String[] {}, "search ghost\nbogus\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n",
                    r.err());
        });
        check("cli failed run prints no stdout", () -> {
            CliResult r = runCli(new String[] {}, "insert a 1\nsize\nsearch ghost\nsize\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertTrue(r.err().startsWith("Error: <stdin>: line 3, column 1:"), "position");
        });
        check("cli korean runtime error position", () -> {
            CliResult r = runCli(new String[] {}, "insert 안녕 세상\n\t search 없는키\n");
            assertEquals(2, r.status());
            assertEquals("Error: <stdin>: line 2, column 3: key '없는키' not found.\n", r.err());
        });
        check("cli stats mode", () -> {
            CliResult r = runCli(new String[] {"--stats", "--variant", "avl"},
                    "insert b 2\ninsert a 1\n");
            assertEquals(0, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().contains("variant               avl\n"), "avl line");
            assertTrue(r.out().contains("rotations             0\n"), "rotations line");
        });
        check("cli json mode", () -> {
            CliResult r = runCli(new String[] {"--json"}, "insert b 2\ninsert a 1\n");
            assertEquals(0, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().startsWith("{\n"), "json opens");
            assertTrue(r.out().contains("  \"variant\": \"plain\",\n"), "variant");
            assertTrue(r.out().endsWith("}\n"), "json closes");
        });
        check("cli unknown traversal order", () -> {
            CliResult r = runCli(new String[] {}, "insert a 1\ntraversal bfs\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 2, column 11: invalid traversal order 'bfs': "
                    + "expected inorder, preorder, postorder or level.\n", r.err());
        });
        check("cli empty stdin succeeds", () -> {
            CliResult r = runCli(new String[] {}, "");
            assertEquals(0, r.status());
            assertEquals("", r.out());
            assertEquals("", r.err());
        });
        check("cli json stats conflict", () -> {
            CliResult r = runCli(new String[] {"--json", "--stats"}, "insert a 1\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertTrue(r.err().contains("cannot be used together"), "conflict message");
        });
        check("cli sample script both variants", () -> {
            // The same script produces the same in-order keys in both variants.
            String script = "insert 30 c\ninsert 20 b\ninsert 10 a\ninsert 40 d\n"
                    + "insert 50 e\ninsert 25 f\ntraversal inorder\nheight\n";
            RunResult plain = runScript(script, "plain");
            RunResult avl = runScript(script, "avl");
            assertTrue(plain.output().startsWith("[10, 20, 25, 30, 40, 50]\n"), "inorder");
            assertTrue(avl.output().startsWith("[10, 20, 25, 30, 40, 50]\n"), "inorder avl");
            assertTrue(plain.height() != avl.height() || plain.comparisons() != avl.comparisons(),
                    "variants differ somewhere");
        });
        check("cli stdin with options after dash", () -> {
            CliResult r = runCli(new String[] {"-", "--json"}, "insert a 1\n");
            assertEquals(0, r.status());
            assertTrue(r.out().contains("\"nodes\": 1,"), "nodes 1");
        });
    }

    private static void cliInputErrorChecks() throws Exception {
        check("cli missing file", () -> {
            Path missing = tempDir.resolve("missing.bst");
            CliResult r = runCli(new String[] {missing.toString()}, "");
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: cannot read '" + missing + "': No such file or directory\n",
                    r.err());
        });
        check("cli directory as file", () -> {
            CliResult r = runCli(new String[] {tempDir.toString()}, "");
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: cannot read '" + tempDir + "': Is a directory\n", r.err());
        });
        check("cli invalid utf8 file", () -> {
            byte[] data = new byte[] {'i', 'n', 's', 'e', 'r', 't', ' ', 'a', ' ', '1', '\n',
                    (byte) 0xFF, '\n'};
            Path path = writeFile("bad.bst", data);
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 11).\n",
                    r.err());
        });
        check("cli invalid utf8 stdin", () -> {
            byte[] data = new byte[] {'s', 'i', 'z', 'e', '\n', (byte) 0x80};
            CliResult r = runCli(new String[] {}, data);
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 5).\n", r.err());
        });
        check("cli invalid utf8 after korean", () -> {
            byte[] prefix = "insert 안녕 세상\n".getBytes(StandardCharsets.UTF_8);
            byte[] data = new byte[prefix.length + 2];
            System.arraycopy(prefix, 0, data, 0, prefix.length);
            data[prefix.length] = (byte) 0xEA;
            data[prefix.length + 1] = (byte) 0xB0;
            CliResult r = runCli(new String[] {}, data);
            assertEquals(3, r.status());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset "
                    + prefix.length + ").\n", r.err());
        });
        check("cli missing file with stats", () -> {
            Path missing = tempDir.resolve("none.bst");
            CliResult r = runCli(new String[] {"--stats", missing.toString()}, "");
            assertEquals(3, r.status());
            assertTrue(r.err().startsWith("Error: cannot read '"), "cannot read");
        });
        check("cli quote and backslash in missing path", () -> {
            Path weird = tempDir.resolve("quo\"te\\slash.bst");
            Path back = tempDir.resolve("back\\slash.bst");
            for (String path : list(weird.toString(), back.toString())) {
                CliResult r = runCli(new String[] {path}, "");
                assertEquals(3, r.status());
                assertEquals("Error: cannot read '" + path + "': No such file or directory\n",
                        r.err());
            }
        });
        check("cli unicode missing file", () -> {
            Path path = tempDir.resolve("한글 이름.bst");
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(3, r.status());
            assertEquals("Error: cannot read '" + path + "': No such file or directory\n",
                    r.err());
        });
    }

    private static void reportResults() {
        for (String failure : failures) {
            System.err.println("FAIL: " + failure);
        }
        System.out.println(passed + " checks passed.");
        if (!failures.isEmpty()) {
            System.exit(1);
        }
    }
}
