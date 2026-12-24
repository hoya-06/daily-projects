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

/**
 * Day 12 — tests for the trie, source decoding, script parsing, the engine,
 * the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out TrieOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class TrieOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private TrieOpsTest() {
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
        tempDir = Files.createTempDirectory("trieops-test-");
        basicTrieChecks();
        deletionChecks();
        clearBuildChecks();
        longestPrefixChecks();
        dumpChecks();
        counterChecks();
        randomizedChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
        reportChecks();
        cliUsageChecks();
        cliRunChecks();
        cliInputChecks();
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

    private static void assertFalse(boolean condition, String message) {
        if (condition) {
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

    private static List<Op> parse(String script) throws ScriptException {
        return ScriptParser.parse(Arrays.asList(SourceReader.splitLines(script).toArray(
                new String[0])));
    }

    private static RunResult runScript(String script) throws ScriptException {
        return Engine.execute(parse(script));
    }

    private static CliResult cli(String[] args, byte[] stdinBytes) {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err, new ByteArrayInputStream(stdinBytes));
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static CliResult cli(String... args) {
        return cli(args, new byte[0]);
    }

    private static Path write(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path;
    }

    // -- trie basics --------------------------------------------------------

    private static void basicTrieChecks() {
        check("empty trie state", () -> {
            Trie trie = new Trie();
            assertEquals(0, trie.size());
            assertEquals(1, trie.nodes());
            assertEquals(0, trie.height());
            assertEquals(List.of(), trie.allWords());
            assertEquals(List.of(), trie.dumpLines());
        });

        check("insert single word", () -> {
            Trie trie = new Trie();
            trie.insert("cat");
            assertEquals(1, trie.size());
            assertEquals(4, trie.nodes());
            assertEquals(3, trie.height());
            assertEquals(1L, trie.inserts());
            assertEquals(0L, trie.duplicates());
            assertEquals(3L, trie.charsVisited());
            assertTrue(trie.contains("cat"), "cat should be stored");
            assertEquals(6L, trie.charsVisited());
        });

        check("insert duplicate changes nothing", () -> {
            Trie trie = new Trie();
            trie.insert("cat");
            trie.insert("cat");
            assertEquals(1, trie.size());
            assertEquals(4, trie.nodes());
            assertEquals(2L, trie.inserts());
            assertEquals(1L, trie.duplicates());
            assertEquals(6L, trie.charsVisited());
        });

        check("shared prefix shares nodes", () -> {
            Trie trie = new Trie();
            for (String word : List.of("car", "card", "care", "cat")) {
                trie.insert(word);
            }
            assertEquals(4, trie.size());
            assertEquals(7, trie.nodes());
            assertEquals(4, trie.height());
            assertEquals(4, trie.count("ca"));
            assertEquals(3, trie.count("car"));
            assertEquals(1, trie.count("cat"));
        });

        check("word that is prefix of another", () -> {
            Trie trie = new Trie();
            trie.insert("app");
            trie.insert("apple");
            assertEquals(2, trie.size());
            assertEquals(List.of("app", "apple"), trie.keys("app"));
            assertTrue(trie.contains("app"), "app should be stored");
            assertTrue(trie.contains("apple"), "apple should be stored");
            assertFalse(trie.contains("ap"), "ap is not a word");
        });

        check("startsWith checks subtree", () -> {
            Trie trie = new Trie();
            trie.insert("apple");
            assertTrue(trie.startsWith("a"), "a starts apple");
            assertTrue(trie.startsWith("app"), "app starts apple");
            assertTrue(trie.startsWith("apple"), "apple starts apple");
            assertFalse(trie.startsWith("apples"), "apples does not start apple");
            assertFalse(trie.startsWith("b"), "b does not start apple");
            assertFalse(trie.startsWith("apx"), "apx does not start apple");
        });

        check("empty queries", () -> {
            Trie trie = new Trie();
            assertFalse(trie.contains("a"), "empty trie has no a");
            assertFalse(trie.startsWith("a"), "empty trie has no prefix a");
            assertEquals(0, trie.count("a"));
            assertEquals(List.of(), trie.keys("a"));
            assertEquals(4L, trie.charsVisited());
        });

        check("keys returns code point order", () -> {
            Trie trie = new Trie();
            for (String word : List.of("banana", "apple", "app", "application", "안녕", "👋", "\ue000")) {
                trie.insert(word);
            }
            assertEquals(List.of("app", "apple", "application", "banana", "안녕", "\ue000", "👋"),
                    trie.keys(""));
        });

        check("keys with prefix lists only matches", () -> {
            Trie trie = new Trie();
            for (String word : List.of("app", "apple", "apply", "apt", "bat")) {
                trie.insert(word);
            }
            assertEquals(List.of("app", "apple", "apply"), trie.keys("app"));
            assertEquals(List.of("app", "apple", "apply", "apt"), trie.keys("ap"));
            assertEquals(List.of(), trie.keys("aq"));
            assertEquals(List.of("bat"), trie.keys("bat"));
            assertEquals(List.of(), trie.keys("batx"));
        });

        check("unicode code point keys", () -> {
            Trie trie = new Trie();
            trie.insert("가");
            trie.insert("가나");
            trie.insert("😀");
            trie.insert("👋");
            assertEquals(List.of("가", "가나", "👋", "😀"), trie.keys(""));
            assertEquals(2, trie.count("가"));
            assertTrue(trie.contains("😀"), "😀 should be stored");
            assertEquals(2, trie.height());
        });

        check("nul inside words", () -> {
            Trie trie = new Trie();
            trie.insert("a\u0000b");
            trie.insert("a\u0000c");
            trie.insert("a");
            assertEquals(3, trie.size());
            assertEquals(List.of("a\u0000b", "a\u0000c"), trie.keys("a\u0000"));
            assertTrue(trie.contains("a\u0000b"), "NUL word should be stored");
            assertEquals(3, trie.count("a"));
            assertTrue(String.join("\n", trie.dumpLines()).contains("\\u0000"),
                    "dump should escape NUL");
        });
    }

    // -- deletion -----------------------------------------------------------

    private static void deletionChecks() {
        check("delete leaf prunes path", () -> {
            Trie trie = new Trie();
            trie.insert("cat");
            trie.delete("cat");
            assertEquals(0, trie.size());
            assertEquals(1, trie.nodes());
            assertEquals(1L, trie.deletes());
            assertEquals(3L, trie.prunedNodes());
            assertEquals(0, trie.height());
        });

        check("delete shared leaf prunes only tail", () -> {
            Trie trie = new Trie();
            trie.insert("car");
            trie.insert("card");
            trie.delete("card");
            assertEquals(1, trie.size());
            assertEquals(4, trie.nodes());
            assertEquals(1L, trie.prunedNodes());
            assertEquals(List.of("car"), trie.keys(""));
        });

        check("delete word that is prefix keeps children", () -> {
            Trie trie = new Trie();
            trie.insert("app");
            trie.insert("apple");
            trie.delete("app");
            assertEquals(1, trie.size());
            assertFalse(trie.contains("app"), "app was deleted");
            assertTrue(trie.contains("apple"), "apple remains");
            assertEquals(0L, trie.prunedNodes());
            assertEquals(List.of("apple"), trie.keys(""));
            assertEquals(5, trie.height());
        });

        check("delete missing word is error", () -> {
            Trie trie = new Trie();
            trie.insert("cat");
            assertThrows(TrieException.class, "word 'car' not found.", () -> trie.delete("car"));
            assertEquals(1, trie.size());
            assertEquals(0L, trie.deletes());
        });

        check("delete missing at prefix is error", () -> {
            Trie trie = new Trie();
            trie.insert("cat");
            assertThrows(TrieException.class, "word 'c' not found.", () -> trie.delete("c"));
            assertEquals(4, trie.nodes());
        });

        check("delete empty trie is error", () -> assertThrows(TrieException.class,
                "word 'a' not found.", () -> new Trie().delete("a")));

        check("delete then reinsert", () -> {
            Trie trie = new Trie();
            trie.insert("dog");
            trie.delete("dog");
            trie.insert("dog");
            assertEquals(1, trie.size());
            assertEquals(4, trie.nodes());
            assertEquals(3L, trie.prunedNodes());
            assertEquals(List.of("dog"), trie.keys(""));
        });

        check("delete every word returns to root", () -> {
            List<String> words = List.of("a", "ab", "abc", "abd", "b", "ba", "안녕", "👋");
            Trie trie = new Trie();
            for (String word : words) {
                trie.insert(word);
            }
            int created = trie.nodes() - 1;
            for (String word : words) {
                trie.delete(word);
            }
            assertEquals(0, trie.size());
            assertEquals(1, trie.nodes());
            assertEquals(0, trie.height());
            assertEquals((long) created, trie.prunedNodes());
        });

        check("pruned nodes total matches created nodes", () -> {
            List<String> words = List.of("car", "card", "care", "cat", "dog", "do");
            Trie trie = new Trie();
            for (String word : words) {
                trie.insert(word);
            }
            int created = trie.nodes() - 1;
            for (String word : words) {
                trie.delete(word);
            }
            assertEquals((long) created, trie.prunedNodes());
            assertEquals(1, trie.nodes());
        });

        check("delete nul word", () -> {
            Trie trie = new Trie();
            trie.insert("a\u0000b");
            trie.delete("a\u0000b");
            assertEquals(0, trie.size());
            assertEquals(1, trie.nodes());
            assertThrows(TrieException.class, "word 'a\u0000b' not found.",
                    () -> trie.delete("a\u0000b"));
        });
    }

    // -- clear and build ----------------------------------------------------

    private static void clearBuildChecks() {
        check("clear keeps counters", () -> {
            Trie trie = new Trie();
            trie.insert("apple");
            trie.contains("apple");
            trie.clear();
            assertEquals(0, trie.size());
            assertEquals(1, trie.nodes());
            assertEquals(0, trie.height());
            assertEquals(1L, trie.inserts());
            assertEquals(1L, trie.lookups());
            assertEquals(10L, trie.charsVisited());
        });

        check("build replaces contents", () -> {
            Trie trie = new Trie();
            trie.insert("old");
            trie.build(List.of("cat", "car", "cards"));
            assertEquals(3, trie.size());
            assertEquals(1L, trie.builds());
            assertFalse(trie.contains("old"), "old should be gone");
            assertEquals(List.of("car", "cards", "cat"), trie.keys(""));
        });

        check("build counts inserts and duplicates", () -> {
            Trie trie = new Trie();
            trie.build(List.of("a", "ab", "a"));
            assertEquals(2, trie.size());
            assertEquals(3L, trie.inserts());
            assertEquals(1L, trie.duplicates());
            assertEquals(1L, trie.builds());
            assertEquals(4L, trie.charsVisited());
        });

        check("build does not count pruned", () -> {
            Trie trie = new Trie();
            trie.insert("old");
            trie.build(List.of("new"));
            assertEquals(0L, trie.prunedNodes());
            assertEquals(4, trie.nodes());
        });

        check("build empty list clears", () -> {
            Trie trie = new Trie();
            trie.insert("old");
            trie.build(List.of());
            assertEquals(0, trie.size());
            assertEquals(1, trie.nodes());
            assertEquals(1L, trie.builds());
            assertFalse(trie.contains("old"), "old should be gone");
        });
    }

    // -- longest prefix -----------------------------------------------------

    private static void longestPrefixChecks() {
        check("longest prefix exact word", () -> {
            Trie trie = new Trie();
            trie.insert("app");
            assertEquals("app", trie.longestPrefix("app"));
        });

        check("longest prefix of longer text", () -> {
            Trie trie = new Trie();
            for (String word : List.of("app", "apple", "application")) {
                trie.insert(word);
            }
            assertEquals("apple", trie.longestPrefix("applesauce"));
            assertEquals("application", trie.longestPrefix("applications"));
            assertEquals("apple", trie.longestPrefix("applet"));
            assertEquals("app", trie.longestPrefix("app"));
            assertEquals("app", trie.longestPrefix("apply"));
        });

        check("longest prefix absent is error", () -> {
            Trie trie = new Trie();
            trie.insert("cat");
            assertThrows(TrieException.class, "no stored word is a prefix of 'cab'.",
                    () -> trie.longestPrefix("cab"));
            assertEquals(1L, trie.lookups());
        });

        check("longest prefix empty trie is error", () -> assertThrows(TrieException.class,
                "no stored word is a prefix of 'anything'.",
                () -> new Trie().longestPrefix("anything")));

        check("longest prefix counts examined characters", () -> {
            Trie trie = new Trie();
            trie.insert("ab");
            assertEquals("ab", trie.longestPrefix("abc"));
            assertEquals(5L, trie.charsVisited());
            assertEquals("ab", trie.longestPrefix("abx"));
            assertEquals(8L, trie.charsVisited());
        });

        check("longest prefix unicode and nul", () -> {
            Trie trie = new Trie();
            trie.insert("안녕");
            trie.insert("안녕하세요");
            trie.insert("a\u0000b");
            assertEquals("안녕하세요", trie.longestPrefix("안녕하세요!"));
            assertEquals("안녕", trie.longestPrefix("안녕히"));
            assertEquals("a\u0000b", trie.longestPrefix("a\u0000bc"));
            assertThrows(TrieException.class, null, () -> trie.longestPrefix("안"));
        });
    }

    // -- dump ---------------------------------------------------------------

    private static void dumpChecks() {
        check("dump preorder with markers", () -> {
            Trie trie = new Trie();
            trie.insert("app");
            trie.insert("apple");
            trie.insert("bat");
            assertEquals(List.of(
                    "U+0061 a (words=2)",
                    "  U+0070 p (words=2)",
                    "    U+0070 p (words=2, terminal)",
                    "      U+006C l (words=1)",
                    "        U+0065 e (words=1, terminal)",
                    "U+0062 b (words=1)",
                    "  U+0061 a (words=1)",
                    "    U+0074 t (words=1, terminal)"), trie.dumpLines());
        });

        check("dump escapes control characters", () -> {
            Trie trie = new Trie();
            trie.insert("a\u0000b");
            trie.insert("a\u007fb");
            List<String> lines = trie.dumpLines();
            assertEquals("U+0061 a (words=2)", lines.get(0));
            assertEquals("  U+0000 \\u0000 (words=1)", lines.get(1));
            assertEquals("    U+0062 b (words=1, terminal)", lines.get(2));
            assertEquals("  U+007F \\u007F (words=1)", lines.get(3));
        });

        check("dump supplementary code point", () -> {
            Trie trie = new Trie();
            trie.insert("👋");
            assertEquals(List.of("U+1F44B 👋 (words=1, terminal)"), trie.dumpLines());
        });

        check("dump korean", () -> {
            Trie trie = new Trie();
            trie.insert("안녕");
            assertEquals(List.of("U+C548 안 (words=1)", "  U+B155 녕 (words=1, terminal)"),
                    trie.dumpLines());
        });

        check("dump children sorted by code point", () -> {
            Trie trie = new Trie();
            for (String ch : List.of("z", "a", "m", "👋", "\ue000")) {
                trie.insert(ch);
            }
            List<String> labels = new ArrayList<>();
            for (String line : trie.dumpLines()) {
                labels.add(line.trim().split(" ")[0]);
            }
            assertEquals(List.of("U+0061", "U+006D", "U+007A", "U+E000", "U+1F44B"), labels);
        });

        check("format helpers", () -> {
            assertEquals("U+0061", Trie.formatCodePoint(0x61));
            assertEquals("U+1F44B", Trie.formatCodePoint(0x1F44B));
            assertEquals("a", Trie.displayChar(0x61));
            assertEquals("\\u0000", Trie.displayChar(0x00));
            assertEquals("\\u001F", Trie.displayChar(0x1F));
            assertEquals("\\u007F", Trie.displayChar(0x7F));
            assertEquals(" ", Trie.displayChar(0x20));
        });
    }

    // -- counters -----------------------------------------------------------

    private static void counterChecks() {
        check("lookups count each query", () -> {
            Trie trie = new Trie();
            trie.insert("app");
            trie.contains("app");
            trie.startsWith("a");
            trie.count("ap");
            trie.keys("a");
            trie.longestPrefix("apple");
            assertEquals(5L, trie.lookups());
        });

        check("chars visited counts failing character", () -> {
            Trie trie = new Trie();
            trie.insert("abc");
            assertEquals(3L, trie.charsVisited());
            assertFalse(trie.contains("abx"), "abx is not stored");
            assertEquals(6L, trie.charsVisited());
            assertEquals(0, trie.count("xyz"));
            assertEquals(7L, trie.charsVisited());
        });

        check("height after operations", () -> {
            Trie trie = new Trie();
            trie.insert("a");
            assertEquals(1, trie.height());
            trie.insert("abcdef");
            assertEquals(6, trie.height());
            trie.delete("abcdef");
            assertEquals(1, trie.height());
            trie.delete("a");
            assertEquals(0, trie.height());
        });
    }

    // -- randomized and stress ----------------------------------------------

    private static long modelNodes(java.util.Set<String> words) {
        java.util.Set<String> prefixes = new java.util.HashSet<>();
        for (String word : words) {
            int index = 0;
            while (index < word.length()) {
                index += Character.charCount(word.codePointAt(index));
                prefixes.add(word.substring(0, index));
            }
        }
        return prefixes.size();
    }

    private static int compareCodePoints(String left, String right) {
        int i = 0;
        int j = 0;
        while (i < left.length() && j < right.length()) {
            int a = left.codePointAt(i);
            int b = right.codePointAt(j);
            if (a != b) {
                return Integer.compare(a, b);
            }
            i += Character.charCount(a);
            j += Character.charCount(b);
        }
        return Integer.compare(left.length() - i, right.length() - j);
    }

    private static void randomizedChecks() {
        check("random operations match reference model", () -> {
            java.util.Random rng = new java.util.Random(12345L);
            String alphabet = "abc안👋\ue000";
            int[] codePoints = alphabet.codePoints().toArray();
            java.util.TreeSet<String> model = new java.util.TreeSet<>(TrieOpsTest::compareCodePoints);
            List<String> pool = new ArrayList<>();
            for (int w = 0; w < 120; w++) {
                int length = 1 + rng.nextInt(5);
                StringBuilder word = new StringBuilder();
                for (int c = 0; c < length; c++) {
                    word.appendCodePoint(codePoints[rng.nextInt(codePoints.length)]);
                }
                pool.add(word.toString());
            }
            Trie trie = new Trie();
            for (int step = 0; step < 400; step++) {
                String word = pool.get(rng.nextInt(pool.size()));
                int choice = rng.nextInt(6);
                if (choice == 0) {
                    trie.insert(word);
                    model.add(word);
                } else if (choice == 1 && model.contains(word)) {
                    trie.delete(word);
                    model.remove(word);
                } else if (choice == 2) {
                    assertEquals(model.contains(word), trie.contains(word));
                } else if (choice == 3) {
                    boolean expected = false;
                    for (String candidate : model) {
                        if (candidate.startsWith(word)) {
                            expected = true;
                            break;
                        }
                    }
                    assertEquals(expected, trie.startsWith(word));
                } else if (choice == 4) {
                    int expected = 0;
                    for (String candidate : model) {
                        if (candidate.startsWith(word)) {
                            expected++;
                        }
                    }
                    assertEquals(expected, trie.count(word));
                } else {
                    List<String> expected = new ArrayList<>();
                    for (String candidate : model) {
                        if (candidate.startsWith(word)) {
                            expected.add(candidate);
                        }
                    }
                    assertEquals(expected, trie.keys(word));
                }
                assertEquals(model.size(), trie.size());
                assertEquals(new ArrayList<>(model), trie.keys(""));
                assertEquals((int) (1L + modelNodes(model)), trie.nodes());
            }
        });

        check("stress 200 words then delete all", () -> {
            Trie trie = new Trie();
            List<String> words = new ArrayList<>();
            for (int index = 0; index < 200; index++) {
                String word = String.format("word%03d", index);
                words.add(word);
                trie.insert(word);
            }
            assertEquals(200, trie.size());
            assertEquals(7, trie.height());
            assertEquals("word100", trie.keys("word1").get(0));
            assertEquals(200, trie.keys("word").size());
            int created = trie.nodes() - 1;
            for (String word : words) {
                trie.delete(word);
            }
            assertEquals(1, trie.nodes());
            assertEquals((long) created, trie.prunedNodes());
            assertEquals(0, trie.size());
        });

        check("long word", () -> {
            Trie trie = new Trie();
            String word = "a".repeat(2000);
            trie.insert(word);
            assertEquals(2000, trie.height());
            assertTrue(trie.contains(word), "long word should be stored");
            assertEquals(1, trie.count("a".repeat(1999)));
            trie.delete(word);
            assertEquals(1, trie.nodes());
        });
    }

    // -- source decoding ----------------------------------------------------

    private static void sourceChecks() {
        check("ascii passthrough", () -> assertEquals("insert cat\n",
                SourceReader.decode("insert cat\n".getBytes(StandardCharsets.UTF_8), "a")));

        check("leading bom dropped", () -> {
            byte[] data = concat(new byte[]{(byte) 0xEF, (byte) 0xBB, (byte) 0xBF},
                    "insert a".getBytes(StandardCharsets.UTF_8));
            assertEquals("insert a", SourceReader.decode(data, "a"));
        });

        check("only one bom dropped", () -> {
            byte[] data = concat(new byte[]{(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                    (byte) 0xEF, (byte) 0xBB, (byte) 0xBF}, "insert a".getBytes(StandardCharsets.UTF_8));
            assertEquals("\ufeffinsert a", SourceReader.decode(data, "a"));
        });

        check("invalid utf8 byte offset", () -> {
            byte[] data = new byte[]{'a', 'b', 'c', (byte) 0xFF, 'd'};
            assertThrows(InputException.class, "'script.trie' is not valid UTF-8 (byte offset 3).",
                    () -> SourceReader.decode(data, "script.trie"));
        });

        check("invalid utf8 offset after korean", () -> {
            byte[] korean = "안".getBytes(StandardCharsets.UTF_8);
            byte[] data = concat(korean, new byte[]{(byte) 0x80});
            assertThrows(InputException.class, "'s' is not valid UTF-8 (byte offset 3).",
                    () -> SourceReader.decode(data, "s"));
        });

        check("overlong and surrogate rejected", () -> {
            for (byte[] bad : List.of(new byte[]{(byte) 0xC0, (byte) 0xAF},
                    new byte[]{(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                    new byte[]{(byte) 0xF5, (byte) 0x80, (byte) 0x80, (byte) 0x80},
                    new byte[]{(byte) 0xE0, (byte) 0x80, (byte) 0x80})) {
                assertThrows(InputException.class, null, () -> SourceReader.decode(bad, "s"));
            }
        });

        check("truncated sequence at end", () -> {
            byte[] data = new byte[]{'a', 'b', (byte) 0xE2, (byte) 0x82};
            assertThrows(InputException.class, "'s' is not valid UTF-8 (byte offset 2).",
                    () -> SourceReader.decode(data, "s"));
        });

        check("split lines lf", () -> assertEquals(List.of("a", "b"),
                SourceReader.splitLines("a\nb\n")));
        check("split lines crlf", () -> assertEquals(List.of("a", "b"),
                SourceReader.splitLines("a\r\nb")));
        check("split lines bare cr", () -> assertEquals(List.of("a", "b"),
                SourceReader.splitLines("a\rb\r")));
        check("split lines mixed", () -> assertEquals(List.of("a", "b", "c", "d"),
                SourceReader.splitLines("a\nb\r\nc\rd")));
        check("split lines empty", () -> assertEquals(List.of(), SourceReader.splitLines("")));
        check("split lines only newline", () -> assertEquals(List.of(""), SourceReader.splitLines("\n")));
        check("split lines no extra trailing", () -> assertEquals(List.of("a"),
                SourceReader.splitLines("a\r\n")));
    }

    private static byte[] concat(byte[] left, byte[] right) {
        byte[] result = Arrays.copyOf(left, left.length + right.length);
        System.arraycopy(right, 0, result, left.length, right.length);
        return result;
    }

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("blank and comment lines", () -> {
            for (String text : List.of("", "   ", "\t\t", "  # comment", "#", "\t# x")) {
                assertEquals(null, ScriptParser.parseLine(text, 1));
            }
        });

        check("inline hash is part of token", () -> {
            Op op = ScriptParser.parseLine("insert a#b", 1);
            assertEquals("a#b", op.word());
        });

        check("every unary command", () -> {
            for (String command : List.of("insert", "contains", "startsWith", "count", "delete",
                    "keys", "longestPrefix")) {
                Op op = ScriptParser.parseLine(command + " word", 2);
                assertEquals(command, op.kind());
                assertEquals("word", op.word());
                assertEquals(2, op.line());
                assertEquals(1, op.column());
            }
        });

        check("zero argument commands", () -> {
            for (String command : List.of("size", "nodes", "height", "empty", "clear", "dump")) {
                Op op = ScriptParser.parseLine(command, 3);
                assertEquals(command, op.kind());
                assertEquals(3, op.line());
                assertEquals(1, op.column());
            }
        });

        check("build collects every word", () -> {
            Op op = ScriptParser.parseLine("build a b c", 1);
            assertEquals("build", op.kind());
            assertEquals(List.of("a", "b", "c"), op.words());
            assertEquals(1, op.column());
        });

        check("tabs and spaces separate tokens", () -> {
            Op op = ScriptParser.parseLine(" \t contains \t 안녕 ", 4);
            assertEquals("contains", op.kind());
            assertEquals("안녕", op.word());
            assertEquals(4, op.line());
        });

        check("command column with leading blanks", () -> {
            Op op = ScriptParser.parseLine("\t  contains x", 1);
            assertEquals(4, op.column());
        });

        check("unknown command", () -> assertScriptError(
                () -> ScriptParser.parseLine("frobnicate a", 5), 5, 1,
                "unknown command 'frobnicate'."));

        check("unknown command column counts code points", () -> assertScriptError(
                () -> ScriptParser.parseLine(" \t안녕 x", 1), 1, 3, "unknown command '안녕'."));

        check("missing argument column", () -> {
            for (String command : List.of("insert", "contains", "startsWith", "count", "delete",
                    "keys", "longestPrefix")) {
                assertScriptError(() -> ScriptParser.parseLine("  " + command, 2),
                        2, 3 + command.length(), command + " requires an argument.");
            }
        });

        check("extra argument position", () -> assertScriptError(
                () -> ScriptParser.parseLine("contains cat dog", 7), 7, 14,
                "unexpected argument 'dog'."));

        check("extra argument code point position", () -> assertScriptError(
                () -> ScriptParser.parseLine("size 안녕", 1), 1, 6,
                "unexpected argument '안녕'."));

        check("zero argument command rejects argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("height 3", 1), 1, 8,
                "unexpected argument '3'."));

        check("build requires an argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("  build", 3), 3, 8,
                "build requires at least one argument."));

        check("column counts code points before extra", () -> assertScriptError(
                () -> ScriptParser.parseLine("contains 안녕 hi", 1), 1, 13,
                "unexpected argument 'hi'."));

        check("parse all lines in order", () -> {
            List<Op> ops = parse("# comment\n\ninsert a\n  insert b\nkeys a\n\tsize\n");
            assertEquals(List.of("insert", "insert", "keys", "size"),
                    List.of(ops.get(0).kind(), ops.get(1).kind(), ops.get(2).kind(),
                            ops.get(3).kind()));
            assertEquals(List.of(3, 4, 5, 6),
                    List.of(ops.get(0).line(), ops.get(1).line(), ops.get(2).line(),
                            ops.get(3).line()));
        });

        check("first error stops parse", () -> {
            try {
                parse("insert a\nbogus\ninsert b\noops");
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals("unknown command 'bogus'.", e.getMessage());
            }
        });

        check("empty script parses to empty list", () -> assertEquals(List.of(), parse("")));
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("empty script", () -> {
            RunResult result = runScript("");
            assertEquals("", result.output());
            assertEquals(0, result.size());
            assertEquals(1, result.nodes());
            assertEquals(1, result.peakNodes());
            assertEquals(0, result.peakSize());
            assertEquals(0, result.height());
            assertEquals(0, result.operations());
            assertEquals(List.of(), result.words());
        });

        check("insert and size nodes height", () -> {
            RunResult result = runScript("insert car\ninsert card\nsize\nnodes\nheight\n");
            assertEquals("2\n5\n4\n", result.output());
            assertEquals(2, result.size());
            assertEquals(5, result.nodes());
            assertEquals(4, result.height());
            assertEquals(2, result.peakSize());
            assertEquals(5, result.peakNodes());
        });

        check("contains startsWith count outputs", () -> {
            RunResult result = runScript("insert app\ninsert apple\ncontains app\ncontains ap\n"
                    + "startsWith app\nstartsWith ap\nstartsWith b\n"
                    + "count app\ncount ap\ncount z\n");
            assertEquals("true\nfalse\ntrue\ntrue\nfalse\n2\n2\n0\n", result.output());
            assertEquals(8L, result.lookups());
        });

        check("keys output", () -> {
            RunResult result = runScript(
                    "insert app\ninsert apple\ninsert ant\nkeys a\nkeys ap\nkeys z\n");
            assertEquals("[ant, app, apple]\n[app, apple]\n[]\n", result.output());
        });

        check("longest prefix output", () -> {
            RunResult result = runScript("insert app\ninsert apple\nlongestPrefix applesauce\n");
            assertEquals("apple\n", result.output());
        });

        check("dump output", () -> {
            RunResult result = runScript("insert ab\ninsert a\ndump\n");
            assertEquals("U+0061 a (words=2, terminal)\n  U+0062 b (words=1, terminal)\n",
                    result.output());
        });

        check("empty and clear", () -> {
            RunResult result = runScript("empty\ninsert a\nempty\nclear\nempty\nsize\nnodes\n");
            assertEquals("true\nfalse\ntrue\n0\n1\n", result.output());
        });

        check("operations count every command", () -> {
            RunResult result = runScript("# comment\ninsert a\n\ncontains a\nsize\nclear\ndump\n");
            assertEquals(5, result.operations());
        });

        check("peak size and nodes kept after clear", () -> {
            RunResult result = runScript("insert apple\ninsert ant\nclear\ninsert a\ndump\n");
            assertEquals(1, result.size());
            assertEquals(2, result.peakSize());
            assertTrue(result.peakNodes() > result.nodes(), "peak must exceed final nodes");
            assertEquals(2, result.nodes());
            assertEquals("U+0061 a (words=1, terminal)\n", result.output());
        });

        check("build replaces and counts", () -> {
            RunResult result = runScript("insert old\nbuild cat car card\nsize\nkeys c\n");
            assertEquals("3\n[car, card, cat]\n", result.output());
            assertEquals(1L, result.builds());
            assertEquals(4L, result.inserts());
            assertEquals(3, result.size());
        });

        check("delete counts and pruned", () -> {
            RunResult result = runScript("insert card\ninsert care\ndelete care\nnodes\nsize\n");
            assertEquals("5\n1\n", result.output());
            assertEquals(1L, result.deletes());
            assertEquals(1L, result.prunedNodes());
        });

        check("chars visited across commands", () -> {
            RunResult result = runScript("insert ab\ncontains ab\nstartsWith a\ncount abc\ndelete ab\n");
            assertEquals(10L, result.charsVisited());
        });

        check("unicode words and prefixes", () -> {
            RunResult result = runScript("insert 안녕\ninsert 안녕하세요\ninsert 👋\n"
                    + "keys 안\ncontains 안녕\nlongestPrefix 안녕하세요!\nstartsWith 👋\n");
            assertEquals("[안녕, 안녕하세요]\ntrue\n안녕하세요\ntrue\n", result.output());
            assertEquals(List.of("안녕", "안녕하세요", "👋"), result.words());
        });

        check("build empty contents with one word", () -> {
            RunResult result = runScript("build solo\nsize\nkeys s\n");
            assertEquals("1\n[solo]\n", result.output());
        });

        check("delete missing reports position", () -> assertScriptError(
                () -> runScript("insert cat\n  delete car\nsize\n"), 2, 3,
                "word 'car' not found."));

        check("syntax error wins over earlier runtime error", () -> assertScriptError(
                () -> runScript("delete missing\nbogus\n"), 2, 1, "unknown command 'bogus'."));

        check("longest prefix absent reports position", () -> assertScriptError(
                () -> runScript("insert cat\nlongestPrefix cab\n"), 2, 1,
                "no stored word is a prefix of 'cab'."));

        check("delete error message includes unicode word", () -> assertScriptError(
                () -> runScript("delete 안녕\n"), 1, 1, "word '안녕' not found."));

        check("format words", () -> {
            assertEquals("[]", Engine.formatWords(List.of()));
            assertEquals("[a]", Engine.formatWords(List.of("a")));
            assertEquals("[a, b, 안녕]", Engine.formatWords(List.of("a", "b", "안녕")));
        });
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("json quote plain", () -> assertEquals("\"hello\"", Report.jsonQuote("hello")));
        check("json quote escapes", () -> assertEquals("\"a\\\"b\\\\c\"",
                Report.jsonQuote("a\"b\\c")));
        check("json quote controls", () -> assertEquals("\"\\n\\r\\t\\b\\f\"",
                Report.jsonQuote("\n\r\t\b\f")));
        check("json quote low controls", () -> assertEquals("\"\\u0000\\u0001\\u001f\"",
                Report.jsonQuote("\u0000\u0001\u001f")));
        check("json quote non ascii readable", () -> assertEquals("\"안녕 👋\"",
                Report.jsonQuote("안녕 👋")));

        check("key width constant", () -> assertEquals(20, Report.KEY_WIDTH));

        check("stats rows in order", () -> {
            RunResult result = runScript("insert app\ninsert apple\ncontains app\n");
            String[] lines = Report.renderStats(result).split("\n");
            List<String> keys = new ArrayList<>();
            for (String line : lines) {
                keys.add(line.substring(0, Report.KEY_WIDTH).trim());
            }
            assertEquals(List.of("size", "peakSize", "nodes", "peakNodes", "height", "operations",
                    "inserts", "duplicates", "deletes", "prunedNodes", "lookups", "builds",
                    "charsVisited", "words"), keys);
        });

        check("stats rows padded", () -> {
            RunResult result = runScript("insert app\n");
            for (String line : Report.renderStats(result).split("\n")) {
                assertEquals("  ", line.substring(Report.KEY_WIDTH, Report.KEY_WIDTH + 2));
                assertEquals(" ", line.substring(Report.KEY_WIDTH - 1, Report.KEY_WIDTH));
            }
        });

        check("stats values", () -> {
            RunResult result = runScript("insert app\ninsert apple\ncontains app\n");
            String text = Report.renderStats(result);
            assertTrue(text.contains("size                  2\n"), "size row");
            assertTrue(text.contains("peakSize              2\n"), "peakSize row");
            assertTrue(text.contains("nodes                 6\n"), "nodes row");
            assertTrue(text.contains("peakNodes             6\n"), "peakNodes row");
            assertTrue(text.contains("height                5\n"), "height row");
            assertTrue(text.contains("operations            3\n"), "operations row");
            assertTrue(text.contains("inserts               2\n"), "inserts row");
            assertTrue(text.contains("duplicates            0\n"), "duplicates row");
            assertTrue(text.contains("deletes               0\n"), "deletes row");
            assertTrue(text.contains("prunedNodes           0\n"), "prunedNodes row");
            assertTrue(text.contains("lookups               1\n"), "lookups row");
            assertTrue(text.contains("builds                0\n"), "builds row");
            assertTrue(text.contains("charsVisited          11\n"), "charsVisited row");
            assertTrue(text.contains("words                 [app, apple]\n"), "words row");
        });

        check("stats empty script", () -> {
            String text = Report.renderStats(runScript(""));
            assertTrue(text.contains("size                  0\n"), "size row");
            assertTrue(text.contains("nodes                 1\n"), "nodes row");
            assertTrue(text.contains("peakNodes             1\n"), "peakNodes row");
            assertTrue(text.contains("height                0\n"), "height row");
            assertTrue(text.contains("words                 []\n"), "words row");
        });

        check("stats unicode words", () -> {
            String text = Report.renderStats(runScript("insert 👋\ninsert 안녕\ninsert a\n"));
            assertTrue(text.contains("words                 [a, 안녕, 👋]\n"), "unicode words row");
        });

        check("json report values", () -> {
            RunResult result = runScript("insert app\ninsert apple\ncontains app\ndelete apple\n");
            String text = Report.renderJson(result);
            assertTrue(text.startsWith("{\n"), "json opens");
            assertTrue(text.endsWith("}\n"), "json ends with newline");
            assertTrue(text.contains("  \"size\": 1,\n"), "size");
            assertTrue(text.contains("  \"peakSize\": 2,\n"), "peakSize");
            assertTrue(text.contains("  \"nodes\": 4,\n"), "nodes");
            assertTrue(text.contains("  \"peakNodes\": 6,\n"), "peakNodes");
            assertTrue(text.contains("  \"height\": 3,\n"), "height");
            assertTrue(text.contains("  \"operations\": 4,\n"), "operations");
            assertTrue(text.contains("  \"inserts\": 2,\n"), "inserts");
            assertTrue(text.contains("  \"duplicates\": 0,\n"), "duplicates");
            assertTrue(text.contains("  \"deletes\": 1,\n"), "deletes");
            assertTrue(text.contains("  \"prunedNodes\": 2,\n"), "prunedNodes");
            assertTrue(text.contains("  \"lookups\": 1,\n"), "lookups");
            assertTrue(text.contains("  \"builds\": 0,\n"), "builds");
            assertTrue(text.contains("  \"charsVisited\": 16,\n"), "charsVisited");
            assertTrue(text.contains("  \"words\": [\"app\"]\n"), "words");
        });

        check("json key order", () -> {
            String[] lines = Report.renderJson(runScript("")).split("\n");
            List<String> keys = new ArrayList<>();
            for (int i = 1; i < lines.length - 1; i++) {
                String line = lines[i].strip();
                keys.add(line.substring(1, line.indexOf('"', 1)));
            }
            assertEquals(List.of("size", "peakSize", "nodes", "peakNodes", "height", "operations",
                    "inserts", "duplicates", "deletes", "prunedNodes", "lookups", "builds",
                    "charsVisited", "words"), keys);
        });

        check("json words quoted and escaped", () -> {
            RunResult result = runScript("insert a\"b\ninsert c\\d\ninsert a\u0000b\n");
            String text = Report.renderJson(result);
            assertTrue(text.contains("\"words\": [\"a\\u0000b\", \"a\\\"b\", \"c\\\\d\"]\n"),
                    "words json: " + text);
        });

        check("json non ascii readable", () -> {
            String text = Report.renderJson(runScript("insert 안녕\n"));
            assertTrue(text.contains("\"안녕\""), "korean word");
            assertFalse(text.contains("\\uc548"), "no ascii escape");
        });
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "asJson default");
            assertFalse(options.asStats(), "asStats default");
            assertFalse(options.wantHelp(), "wantHelp default");
        });

        check("options after file and double dash", () -> {
            Cli.Options first = Cli.parseArgs(new String[]{"script.trie", "--stats"});
            assertEquals("script.trie", first.file());
            assertTrue(first.asStats(), "stats flag");
            Cli.Options second = Cli.parseArgs(new String[]{"--", "--stats"});
            assertEquals("--stats", second.file());
            assertFalse(second.asStats(), "dash dash stops options");
        });

        check("dash means stdin", () -> assertEquals("-", Cli.parseArgs(new String[]{"-"}).file()));

        check("help skips file count validation", () ->
                assertTrue(Cli.parseArgs(new String[]{"a", "b", "--help"}).wantHelp(),
                        "help flag"));

        check("unknown option raises even with help", () -> assertThrows(
                Cli.UsageException.class, "unknown option '--bogus'.",
                () -> Cli.parseArgs(new String[]{"--help", "--bogus"})));

        check("json and stats flags", () -> {
            assertTrue(Cli.parseArgs(new String[]{"--json"}).asJson(), "json flag");
            assertTrue(Cli.parseArgs(new String[]{"--stats"}).asStats(), "stats flag");
        });

        check("unknown option", () -> assertThrows(Cli.UsageException.class,
                "unknown option '--bogus'.", () -> Cli.parseArgs(new String[]{"--bogus"})));
        check("short unknown option", () -> assertThrows(Cli.UsageException.class,
                "unknown option '-x'.", () -> Cli.parseArgs(new String[]{"-x"})));
        check("too many files", () -> assertThrows(Cli.UsageException.class,
                "expected at most one input file, got 3.",
                () -> Cli.parseArgs(new String[]{"a.trie", "b.trie", "c.trie"})));
        check("json and stats conflict", () -> assertThrows(Cli.UsageException.class,
                "options '--json' and '--stats' cannot be used together.",
                () -> Cli.parseArgs(new String[]{"--json", "--stats"})));

        check("help exits zero", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });

        check("short help", () -> {
            CliResult result = cli("-h");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
        });

        check("usage error message", () -> {
            CliResult result = cli("--bogus");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'trieops --help' for more information.\n", result.err());
        });
    }

    private static void cliRunChecks() throws IOException {
        check("stdin script", () -> {
            CliResult result = cli(new String[0], "insert cat\ncontains cat\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("true\n", result.out());
            assertEquals("", result.err());
        });

        check("dash reads stdin", () -> {
            CliResult result = cli(new String[]{"-"}, "insert cat\nsize\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("1\n", result.out());
        });

        check("file script", () -> {
            Path path = write("s.trie", "insert a\ninsert ab\nkeys a\n"
                    .getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("[a, ab]\n", result.out());
        });

        check("file with bom and crlf", () -> {
            byte[] data = concat(new byte[]{(byte) 0xEF, (byte) 0xBB, (byte) 0xBF},
                    "insert a\r\ncontains a\r".getBytes(StandardCharsets.UTF_8));
            Path path = write("bom.trie", data);
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("true\n", result.out());
        });

        check("file with bare cr", () -> {
            Path path = write("cr.trie", "insert a\rinsert b\rsize\r"
                    .getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(2 + "\n", result.out());
            assertEquals(0, result.status());
        });

        check("stats flag", () -> {
            CliResult result = cli(new String[]{"--stats"}, "insert a\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().contains("size                  1\n"), "size row");
            assertTrue(result.out().contains("words                 [a]\n"), "words row");
        });

        check("json flag", () -> {
            CliResult result = cli(new String[]{"--json"}, "insert a\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("{\n"), "json opens");
            assertTrue(result.out().contains("\"words\": [\"a\"]"), "words row");
        });

        check("syntax error exit two", () -> {
            CliResult result = cli(new String[0], "insert a\nbogus x\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n",
                    result.err());
        });

        check("runtime error exit two and no output", () -> {
            CliResult result = cli(new String[0], "size\ndelete ghost\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: word 'ghost' not found.\n",
                    result.err());
        });

        check("syntax error wins over earlier runtime error", () -> {
            CliResult result = cli(new String[0], "delete ghost\nwhat\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(2, result.status());
            assertTrue(result.err().contains("line 2, column 1: unknown command 'what'."),
                    "syntax error reported: " + result.err());
        });

        check("syntax error in named file", () -> {
            Path path = write("bad.trie", "insert a\n  keys\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(2, result.status());
            assertEquals("Error: " + path + ": line 2, column 7: keys requires an argument.\n",
                    result.err());
        });

        check("empty script succeeds with no output", () -> {
            CliResult result = cli(new String[0], new byte[0]);
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });

        check("comment only script succeeds", () -> {
            CliResult result = cli(new String[0], "# just a comment\n\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
    }

    private static void cliInputChecks() throws IOException {
        check("missing file exit three", () -> {
            Path missing = tempDir.resolve("nope.trie");
            CliResult result = cli(missing.toString());
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: cannot read '" + missing + "': No such file or directory\n",
                    result.err());
        });

        check("directory exit three", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(3, result.status());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    "directory error: " + result.err());
        });

        check("invalid utf8 exit three", () -> {
            Path path = write("invalid.trie", new byte[]{'i', 'n', 's', 'e', 'r', 't', ' ', 'a',
                    (byte) 0xFF, '\n'});
            CliResult result = cli(path.toString());
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 8).\n",
                    result.err());
        });
    }

    // -- results ------------------------------------------------------------

    private static void reportResults() {
        System.out.println("passed: " + passed);
        if (failures.isEmpty()) {
            System.out.println("all checks passed");
            return;
        }
        System.out.println("failed: " + failures.size());
        for (String failure : failures) {
            System.out.println("FAIL: " + failure);
        }
        System.exit(1);
    }
}
