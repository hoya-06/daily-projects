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
 * Day 11 — tests for key order, the min and max heaps, source decoding,
 * script parsing, the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out HeapOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class HeapOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private HeapOpsTest() {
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
        tempDir = Files.createTempDirectory("heapops-test-");
        keyOrderChecks();
        entryChecks();
        minHeapChecks();
        maxHeapChecks();
        buildAndSortChecks();
        randomizedChecks();
        parseChecks();
        sourceChecks();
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

    private static List<String> list(String... items) {
        return Arrays.asList(items);
    }

    private static List<String> labels(BinaryHeap heap) {
        List<String> result = new ArrayList<>();
        for (int index = 0; index < heap.size(); index++) {
            result.add(heap.entryAt(index).label());
        }
        return result;
    }

    private static void assertHeapProperty(BinaryHeap heap) {
        long saved = heap.comparisons();
        for (int index = 1; index < heap.size(); index++) {
            int parent = (index - 1) / 2;
            BinaryHeap.Entry child = heap.entryAt(index);
            BinaryHeap.Entry above = heap.entryAt(parent);
            boolean ok;
            int cmp = KeyOrder.compare(above.key(), child.key());
            if (cmp != 0) {
                ok = heap.variant().equals("min") ? cmp < 0 : cmp > 0;
            } else {
                ok = above.seq() < child.seq();
            }
            assertTrue(ok, "heap property broken at index " + index);
        }
        // Comparisons were not touched by this check anyway; keep the field stable.
        assertEquals(saved, heap.comparisons());
    }

    private static RunResult runScript(String script, String variant) throws Exception {
        List<String> lines = SourceReader.splitLines(SourceReader.decode(
                script.getBytes(StandardCharsets.UTF_8), "test.heap"));
        List<Op> ops = ScriptParser.parse(lines);
        return Engine.execute(ops, variant);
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

    // -- key order ----------------------------------------------------------

    private static void keyOrderChecks() {
        check("key order ascii", () -> {
            assertEquals(-1, KeyOrder.compare("a", "b"));
            assertEquals(1, KeyOrder.compare("b", "a"));
            assertEquals(0, KeyOrder.compare("a", "a"));
        });
        check("key order text not numeric", () -> {
            assertEquals(-1, KeyOrder.compare("10", "9"));
            assertEquals(1, KeyOrder.compare("9", "10"));
        });
        check("key order code points not utf16", () -> {
            assertEquals(-1, KeyOrder.compare("\uE000", "👋"));
            assertEquals(1, KeyOrder.compare("👋", "\uE000"));
        });
        check("key order korean and emoji", () -> {
            assertEquals(-1, KeyOrder.compare("안녕", "👋"));
            assertEquals(-1, KeyOrder.compare("a", "안녕"));
            assertEquals(-1, KeyOrder.compare("가", "힣"));
        });
        check("key order prefix and empty", () -> {
            assertEquals(-1, KeyOrder.compare("", "a"));
            assertEquals(1, KeyOrder.compare("a", ""));
            assertEquals(-1, KeyOrder.compare("a", "a\0b"));
            assertEquals(0, KeyOrder.compare("", ""));
        });
    }

    private static void entryChecks() {
        check("entry label", () -> {
            assertEquals("k=v", new BinaryHeap.Entry("k", "v", 1).label());
            assertEquals("k=", new BinaryHeap.Entry("k", "", 2).label());
            assertEquals("k=a=b", new BinaryHeap.Entry("k", "a=b", 3).label());
        });
        check("valid variants and invalid variant", () -> {
            assertEquals("min", new BinaryHeap("min").variant());
            assertEquals("max", new BinaryHeap("max").variant());
            assertThrows(IllegalArgumentException.class, "unknown variant 'median'",
                    () -> new BinaryHeap("median"));
        });
        check("heap exception is runtime exception", () -> {
            assertTrue(RuntimeException.class.isAssignableFrom(HeapException.class),
                    "HeapException should be unchecked");
        });
    }

    // -- min heap -----------------------------------------------------------

    private static void minHeapChecks() {
        check("empty heap basics", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            assertEquals(0, heap.size());
            assertEquals(0, heap.capacity());
            assertEquals(List.of(), heap.entries());
            assertEquals(List.of(), heap.dumpLines());
            assertEquals(List.of(), heap.sortLines());
            assertTrue(!heap.contains("a"), "empty heap cannot contain a key");
        });
        check("empty peek and pop throw", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            assertThrows(HeapException.class, "heap is empty.", heap::peek);
            assertThrows(HeapException.class, "heap is empty.", heap::pop);
        });
        check("push keeps root minimum", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            List<String> keys = new ArrayList<>();
            for (String key : list("30", "10", "50", "20", "40")) {
                heap.push(key, "v" + key);
                keys.add(key);
                String expected = keys.stream().sorted().findFirst().orElseThrow();
                assertEquals(expected, heap.peek().key());
                assertHeapProperty(heap);
            }
        });
        check("pop order ascending", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            for (String key : list("5", "1", "4", "1", "3")) {
                heap.push(key, "x");
            }
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 5; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("1", "1", "3", "4", "5"), popped);
            assertEquals(0, heap.size());
            assertEquals(8, heap.capacity());
        });
        check("equal keys pop fifo", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("7", "first");
            heap.push("3", "low");
            heap.push("7", "second");
            heap.push("7", "third");
            heap.push("3", "low2");
            List<String> values = new ArrayList<>();
            for (int i = 0; i < 5; i++) {
                values.add(heap.pop().value());
            }
            assertEquals(list("low", "low2", "first", "second", "third"), values);
        });
        check("peek does not remove", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("2", "b");
            heap.push("1", "a");
            assertEquals("1=a", heap.peek().label());
            assertEquals("1=a", heap.peek().label());
            assertEquals(2, heap.size());
        });
        check("contains scans array and counts", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("5", "e");
            heap.push("1", "a");
            heap.push("3", "c");
            long before = heap.comparisons();
            assertTrue(heap.contains("3"), "3 is present");
            assertEquals(3L, heap.comparisons() - before);
            assertTrue(!heap.contains("9"), "9 is absent");
            assertEquals(6L, heap.comparisons() - before);
            assertEquals(3, heap.size());
        });
        check("contains matches key not value", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("a", "value");
            assertTrue(heap.contains("a"), "key present");
            assertTrue(!heap.contains("value"), "value is not a key");
        });
        check("delete missing key throws", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("a", "1");
            assertThrows(HeapException.class, "key 'ghost' not found.", () -> heap.delete("ghost"));
            assertEquals(1, heap.size());
        });
        check("delete on empty throws not found", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            assertThrows(HeapException.class, "key 'x' not found.", () -> heap.delete("x"));
        });
        check("delete root repairs by sift down", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            for (String key : list("4", "2", "6", "1", "3", "5", "7")) {
                heap.push(key, "v" + key);
            }
            heap.delete("1");
            assertEquals(6, heap.size());
            assertHeapProperty(heap);
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 6; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("2", "3", "4", "5", "6", "7"), popped);
        });
        check("delete last element no swap or sift", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("2", "b");
            heap.push("1", "a");
            heap.push("3", "c");
            long swapsBefore = heap.swaps();
            long upsBefore = heap.siftUps();
            long downsBefore = heap.siftDowns();
            String lastKey = heap.entryAt(heap.size() - 1).key();
            heap.delete(lastKey);
            assertEquals(swapsBefore, heap.swaps());
            assertEquals(upsBefore, heap.siftUps());
            assertEquals(downsBefore, heap.siftDowns());
            assertEquals(2, heap.size());
        });
        check("delete middle sifts down when last belongs below", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            for (String key : list("1", "2", "3", "4", "5")) {
                heap.push(key, "v" + key);
            }
            long upsBefore = heap.siftUps();
            long downsBefore = heap.siftDowns();
            long swapsBefore = heap.swaps();
            heap.delete("2");
            assertEquals(upsBefore + 1, heap.siftUps());
            assertEquals(downsBefore + 1, heap.siftDowns());
            assertTrue(heap.swaps() > swapsBefore, "sift down should swap");
            assertHeapProperty(heap);
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 4; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("1", "3", "4", "5"), popped);
        });
        check("delete middle sifts up when last belongs above", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.build(List.of(new Pair("a", "1"), new Pair("k", "2"), new Pair("b", "3"),
                    new Pair("l", "4"), new Pair("m", "5"), new Pair("c", "6"),
                    new Pair("d", "7")));
            long upsBefore = heap.siftUps();
            long downsBefore = heap.siftDowns();
            heap.delete("l");
            assertEquals(upsBefore + 1, heap.siftUps());
            assertEquals(downsBefore, heap.siftDowns());
            assertHeapProperty(heap);
            assertEquals(6, heap.size());
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 6; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("a", "b", "c", "d", "k", "m"), popped);
        });
        check("delete single element", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("only", "v");
            heap.delete("only");
            assertEquals(0, heap.size());
            assertEquals(List.of(), heap.entries());
        });
        check("delete duplicate removes first in array order", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("a", "first");
            heap.push("b", "mid");
            heap.push("a", "second");
            heap.push("c", "last");
            heap.delete("a");
            assertEquals(3, heap.size());
            List<String> values = new ArrayList<>();
            for (int i = 0; i < 3; i++) {
                values.add(heap.pop().value());
            }
            assertEquals(list("second", "mid", "last"), values);
        });
        check("clear empties keeps capacity and counters", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            for (int i = 0; i < 10; i++) {
                heap.push(Integer.toString(i), "v");
            }
            int capacity = heap.capacity();
            long comparisons = heap.comparisons();
            heap.clear();
            assertEquals(0, heap.size());
            assertEquals(capacity, heap.capacity());
            assertEquals(comparisons, heap.comparisons());
            assertEquals(List.of(), heap.dumpLines());
            assertEquals(List.of(), heap.entries());
        });
        check("capacity grows by doubling", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            assertEquals(0, heap.capacity());
            heap.push("1", "a");
            assertEquals(8, heap.capacity());
            assertEquals(1L, heap.reallocations());
            for (int i = 2; i <= 8; i++) {
                heap.push(Integer.toString(i), "v");
            }
            assertEquals(8, heap.capacity());
            heap.push("9", "v");
            assertEquals(16, heap.capacity());
            assertEquals(2L, heap.reallocations());
            for (int i = 10; i <= 16; i++) {
                heap.push(Integer.toString(i), "v");
            }
            assertEquals(16, heap.capacity());
            heap.push("17", "v");
            assertEquals(32, heap.capacity());
            assertEquals(3L, heap.reallocations());
        });
        check("sift counters after three pushes", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("2", "b");
            heap.push("3", "c");
            heap.push("1", "a");
            assertEquals(3L, heap.siftUps());
            assertEquals(1L, heap.swaps());
            assertEquals(2L, heap.comparisons());
            assertEquals(0L, heap.siftDowns());
        });
        check("dump tree layout", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            String[][] pairs = {{"30", "c"}, {"10", "a"}, {"50", "e"}, {"20", "b"},
                    {"40", "d"}};
            for (String[] pair : pairs) {
                heap.push(pair[0], pair[1]);
            }
            assertEquals(list("0: 10=a", "  1: 20=b", "    3: 30=c", "    4: 40=d",
                    "  2: 50=e"), heap.dumpLines());
        });
        check("dump empty and single", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            assertEquals(List.of(), heap.dumpLines());
            heap.push("a", "1");
            assertEquals(list("0: a=1"), heap.dumpLines());
        });
        check("unusual keys and values", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("a=b", "c=d");
            heap.push("해시#", "값");
            heap.push("👋", "반가워");
            heap.push("\uE000", "private");
            heap.push("a\0b", "nul");
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 5; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("a\0b", "a=b", "해시#", "\uE000", "👋"), popped);
        });
    }

    // -- max heap -----------------------------------------------------------

    private static void maxHeapChecks() {
        check("max heap property and pop order", () -> {
            BinaryHeap heap = new BinaryHeap("max");
            List<String> keys = new ArrayList<>();
            for (String key : list("3", "1", "4", "1", "5", "9", "2", "6")) {
                heap.push(key, "v");
                keys.add(key);
                String expected = keys.stream().sorted((a, b) -> KeyOrder.compare(b, a))
                        .findFirst().orElseThrow();
                assertEquals(expected, heap.peek().key());
                assertHeapProperty(heap);
            }
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 8; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("9", "6", "5", "4", "3", "2", "1", "1"), popped);
        });
        check("max heap ties are still fifo", () -> {
            BinaryHeap heap = new BinaryHeap("max");
            heap.push("5", "first");
            heap.push("5", "second");
            heap.push("1", "low");
            heap.push("5", "third");
            List<String> values = new ArrayList<>();
            for (int i = 0; i < 4; i++) {
                values.add(heap.pop().value());
            }
            assertEquals(list("first", "second", "third", "low"), values);
        });
        check("max heap sort descending and non destructive", () -> {
            BinaryHeap heap = new BinaryHeap("max");
            for (String key : list("1", "3", "2", "5", "4")) {
                heap.push(key, "v" + key);
            }
            assertEquals(list("5=v5", "4=v4", "3=v3", "2=v2", "1=v1"), heap.sortLines());
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 5; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("5", "4", "3", "2", "1"), popped);
        });
        check("max heap build and delete", () -> {
            BinaryHeap heap = new BinaryHeap("max");
            heap.build(List.of(new Pair("4", "d"), new Pair("9", "i"), new Pair("1", "a"),
                    new Pair("7", "g"), new Pair("3", "c"), new Pair("8", "h")));
            assertHeapProperty(heap);
            assertEquals("9", heap.peek().key());
            heap.delete("9");
            assertHeapProperty(heap);
            heap.delete("1");
            assertHeapProperty(heap);
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 4; i++) {
                popped.add(heap.pop().key());
            }
            assertEquals(list("8", "7", "4", "3"), popped);
        });
    }

    // -- build and sort -----------------------------------------------------

    private static void buildAndSortChecks() {
        check("build replaces contents and heapifies", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("old", "x");
            heap.build(List.of(new Pair("9", "i"), new Pair("4", "d"), new Pair("7", "g"),
                    new Pair("1", "a"), new Pair("8", "h")));
            assertEquals(5, heap.size());
            assertEquals(8, heap.capacity());
            assertEquals(1L, heap.reallocations());
            assertHeapProperty(heap);
            assertEquals("1", heap.peek().key());
            assertEquals("1", heap.pop().key());
            assertEquals("4", heap.pop().key());
        });
        check("build assigns sequence in listed order", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.build(List.of(new Pair("5", "first"), new Pair("5", "second"),
                    new Pair("5", "third")));
            List<String> values = new ArrayList<>();
            for (int i = 0; i < 3; i++) {
                values.add(heap.pop().value());
            }
            assertEquals(list("first", "second", "third"), values);
        });
        check("build grows capacity in one reallocation", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            List<Pair> pairs = new ArrayList<>();
            for (int i = 0; i < 20; i++) {
                pairs.add(new Pair(Integer.toString(i), "v"));
            }
            heap.build(pairs);
            assertEquals(32, heap.capacity());
            assertEquals(1L, heap.reallocations());
        });
        check("build empty list clears size", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.push("a", "1");
            heap.build(List.of());
            assertEquals(0, heap.size());
            assertEquals(List.of(), heap.entries());
        });
        check("build with duplicates keeps fifo", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.build(List.of(new Pair("2", "b"), new Pair("1", "x"), new Pair("2", "c"),
                    new Pair("1", "y")));
            List<String> values = new ArrayList<>();
            for (int i = 0; i < 4; i++) {
                values.add(heap.pop().value());
            }
            assertEquals(list("x", "y", "b", "c"), values);
        });
        check("sort is non destructive and ordered", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            for (String key : list("30", "10", "20", "10")) {
                heap.push(key, "v" + key);
            }
            List<String> before = labels(heap);
            assertEquals(list("10=v10", "10=v10", "20=v20", "30=v30"), heap.sortLines());
            assertEquals(before, labels(heap));
            assertEquals(4, heap.size());
        });
        check("sort repeated calls and pop order agree", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.build(List.of(new Pair("3", "c"), new Pair("1", "a"), new Pair("2", "b")));
            List<String> first = heap.sortLines();
            List<String> second = heap.sortLines();
            assertEquals(list("1=a", "2=b", "3=c"), first);
            assertEquals(first, second);
            List<String> popped = new ArrayList<>();
            for (int i = 0; i < 3; i++) {
                popped.add(heap.pop().label());
            }
            assertEquals(first, popped);
        });
        check("sort single and empty", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            assertEquals(List.of(), heap.sortLines());
            heap.push("x", "y");
            assertEquals(list("x=y"), heap.sortLines());
        });
        check("sort counts work", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.build(List.of(new Pair("1", "a"), new Pair("2", "b"), new Pair("3", "c")));
            long cmp = heap.comparisons();
            long sw = heap.swaps();
            long down = heap.siftDowns();
            heap.sortLines();
            assertTrue(heap.comparisons() > cmp, "sort comparisons");
            assertTrue(heap.swaps() > sw, "sort swaps");
            assertTrue(heap.siftDowns() > down, "sort sift downs");
        });
        check("sort tie order is fifo", () -> {
            BinaryHeap heap = new BinaryHeap("min");
            heap.build(List.of(new Pair("1", "a"), new Pair("1", "b"), new Pair("1", "c")));
            assertEquals(list("1=a", "1=b", "1=c"), heap.sortLines());
        });
    }

    // -- randomized ---------------------------------------------------------

    private static void randomizedChecks() {
        check("random min heap matches sorted order", () -> {
            Random rng = new Random(1234);
            String[] alphabet = {"a", "b", "c", "d", "e", "z", "안", "👋"};
            for (int trial = 0; trial < 3; trial++) {
                BinaryHeap heap = new BinaryHeap("min");
                List<String> keys = new ArrayList<>();
                for (int i = 0; i < 120; i++) {
                    String key = alphabet[rng.nextInt(alphabet.length)];
                    heap.push(key, Integer.toString(i));
                    keys.add(key);
                    assertHeapProperty(heap);
                }
                List<String> expected = new ArrayList<>(keys);
                expected.sort(KeyOrder::compare);
                List<String> popped = new ArrayList<>();
                for (int i = 0; i < 120; i++) {
                    popped.add(heap.pop().key());
                }
                assertEquals(expected, popped);
            }
        });
        check("random max heap matches sorted order", () -> {
            Random rng = new Random(4321);
            String[] alphabet = {"a", "b", "c", "d", "e", "z", "안", "👋"};
            for (int trial = 0; trial < 3; trial++) {
                BinaryHeap heap = new BinaryHeap("max");
                List<String> keys = new ArrayList<>();
                for (int i = 0; i < 120; i++) {
                    String key = alphabet[rng.nextInt(alphabet.length)];
                    heap.push(key, Integer.toString(i));
                    keys.add(key);
                    assertHeapProperty(heap);
                }
                List<String> expected = new ArrayList<>(keys);
                expected.sort((a, b) -> KeyOrder.compare(b, a));
                List<String> popped = new ArrayList<>();
                for (int i = 0; i < 120; i++) {
                    popped.add(heap.pop().key());
                }
                assertEquals(expected, popped);
            }
        });
        check("sort lines match repeated pops", () -> {
            Random rng = new Random(7);
            for (String variant : list("min", "max")) {
                BinaryHeap heap = new BinaryHeap(variant);
                List<Pair> pairs = new ArrayList<>();
                for (int i = 0; i < 40; i++) {
                    pairs.add(new Pair(Integer.toString(rng.nextInt(15)), Integer.toString(i)));
                }
                heap.build(pairs);
                List<String> sorted = heap.sortLines();
                List<String> popped = new ArrayList<>();
                for (int i = 0; i < 40; i++) {
                    popped.add(heap.pop().label());
                }
                assertEquals(sorted, popped);
            }
        });
    }

    // -- parsing ------------------------------------------------------------

    private static void parseChecks() {
        check("blank and comment lines", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("  \t ", 2));
            assertEquals(null, ScriptParser.parseLine("# comment", 3));
            assertEquals(null, ScriptParser.parseLine("   # indented", 4));
        });
        check("push tokens and columns", () -> {
            Op op = ScriptParser.parseLine(" \t push\t a \t b  ", 3);
            assertEquals("push", op.kind());
            assertEquals(3, op.line());
            assertEquals(4, op.column());
            assertEquals("a", op.key());
            assertEquals("b", op.value());
        });
        check("zero argument commands", () -> {
            for (String command : list("pop", "peek", "size", "empty", "clear", "sort", "dump")) {
                Op op = ScriptParser.parseLine(command, 1);
                assertEquals(command, op.kind());
                assertEquals(1, op.column());
                assertEquals(null, op.key());
                assertEquals(null, op.value());
            }
        });
        check("one argument commands", () -> {
            for (String command : list("contains", "delete")) {
                Op op = ScriptParser.parseLine(command + " k", 2);
                assertEquals(command, op.kind());
                assertEquals(2, op.line());
                assertEquals(1, op.column());
                assertEquals("k", op.key());
                assertEquals(null, op.value());
            }
        });
        check("hash and equals inside tokens kept", () -> {
            Op op = ScriptParser.parseLine("push a#b value#1", 1);
            assertEquals("a#b", op.key());
            assertEquals("value#1", op.value());
            Op eq = ScriptParser.parseLine("push a=b c=d=e", 1);
            assertEquals("a=b", eq.key());
            assertEquals("c=d=e", eq.value());
        });
        check("build pairs", () -> {
            Op op = ScriptParser.parseLine("build a=1 b=2", 1);
            assertEquals("build", op.kind());
            assertEquals(List.of(new Pair("a", "1"), new Pair("b", "2")), op.pairs());
        });
        check("build splits at first equals and allows empty value", () -> {
            Op op = ScriptParser.parseLine("build a=b=c x=", 1);
            assertEquals(List.of(new Pair("a", "b=c"), new Pair("x", "")), op.pairs());
        });
        check("build requires an argument", () -> {
            assertScriptError(() -> ScriptParser.parseLine("build", 1), 1, 6,
                    "build requires at least one argument.");
            assertScriptError(() -> ScriptParser.parseLine("build   ", 1), 1, 6,
                    "build requires at least one argument.");
            assertScriptError(() -> ScriptParser.parseLine("  build\t", 1), 1, 8,
                    "build requires at least one argument.");
        });
        check("build invalid entry missing equals", () -> {
            assertScriptError(() -> ScriptParser.parseLine("build a=1 bad b=2", 1), 1, 11,
                    "invalid build entry 'bad': expected KEY=VALUE.");
        });
        check("build invalid entry empty key", () -> {
            assertScriptError(() -> ScriptParser.parseLine("build a=1 =value", 1), 1, 11,
                    "invalid build entry '=value': expected KEY=VALUE.");
        });
        check("build error column after korean entry", () -> {
            assertScriptError(() -> ScriptParser.parseLine("build 안녕=세상 잘못", 1), 1, 13,
                    "invalid build entry '잘못': expected KEY=VALUE.");
        });
        check("unknown command", () -> {
            assertScriptError(() -> ScriptParser.parseLine("  insert a 1", 2), 2, 3,
                    "unknown command 'insert'.");
            assertScriptError(() -> ScriptParser.parseLine("  \t명령", 1), 1, 4,
                    "unknown command '명령'.");
        });
        check("missing arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("push a", 1), 1, 5,
                    "push requires two arguments.");
            assertScriptError(() -> ScriptParser.parseLine("  contains", 1), 1, 11,
                    "contains requires an argument.");
        });
        check("unexpected arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("size extra", 1), 1, 6,
                    "unexpected argument 'extra'.");
            assertScriptError(() -> ScriptParser.parseLine("push a b c", 1), 1, 10,
                    "unexpected argument 'c'.");
            assertScriptError(() -> ScriptParser.parseLine("contains 안녕 여분", 1), 1, 13,
                    "unexpected argument '여분'.");
            assertScriptError(() -> ScriptParser.parseLine("pop 1", 1), 1, 5,
                    "unexpected argument '1'.");
        });
        check("parse script skips blanks and comments", () -> {
            List<Op> ops = ScriptParser.parse(List.of("# comment", "push a 1", "", "  pop  ",
                    "size"));
            assertEquals(3, ops.size());
            assertEquals("push", ops.get(0).kind());
            assertEquals(2, ops.get(0).line());
            assertEquals("pop", ops.get(1).kind());
            assertEquals(4, ops.get(1).line());
            assertEquals("size", ops.get(2).kind());
            assertEquals(5, ops.get(2).line());
        });
        check("first parse error stops", () -> {
            assertScriptError(() -> ScriptParser.parse(list("bogus", "also bogus")), 1, 1,
                    "unknown command 'bogus'.");
        });
        check("empty script parses to nothing", () -> {
            assertEquals(List.of(), ScriptParser.parse(List.of()));
        });
    }

    // -- source -------------------------------------------------------------

    private static void sourceChecks() {
        check("decode plain and unicode", () -> {
            assertEquals("push a 1\n", SourceReader.decode("push a 1\n".getBytes(
                    StandardCharsets.UTF_8), "s"));
            String text = "push 안녕 👋\n";
            assertEquals(text, SourceReader.decode(text.getBytes(StandardCharsets.UTF_8), "s"));
        });
        check("decode drops one leading bom", () -> {
            byte[] bom = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            byte[] one = new byte[bom.length + 5];
            System.arraycopy(bom, 0, one, 0, 3);
            System.arraycopy("size\n".getBytes(StandardCharsets.UTF_8), 0, one, 3, 5);
            assertEquals("size\n", SourceReader.decode(one, "s"));
            byte[] two = new byte[6];
            System.arraycopy(bom, 0, two, 0, 3);
            System.arraycopy(bom, 0, two, 3, 3);
            assertEquals("\uFEFF", SourceReader.decode(two, "s"));
        });
        check("decode invalid utf8 offset", () -> {
            byte[] data = "size\n".getBytes(StandardCharsets.UTF_8);
            byte[] bad = Arrays.copyOf(data, data.length + 1);
            bad[bad.length - 1] = (byte) 0xFF;
            assertThrows(InputException.class, "'s.heap' is not valid UTF-8 (byte offset 5).",
                    () -> SourceReader.decode(bad, "s.heap"));
            assertThrows(InputException.class, "'<stdin>' is not valid UTF-8 (byte offset 0).",
                    () -> SourceReader.decode(new byte[] {(byte) 0xC0, (byte) 0xAF}, "<stdin>"));
        });
        check("decode invalid surrogate and overlong", () -> {
            assertThrows(InputException.class, null,
                    () -> SourceReader.decode(new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                            "<stdin>"));
            assertThrows(InputException.class, null,
                    () -> SourceReader.decode(new byte[] {(byte) 0xF4, (byte) 0x90, (byte) 0x80,
                            (byte) 0x80}, "<stdin>"));
        });
        check("split lines lf crlf cr", () -> {
            assertEquals(list("a", "b", "c", "d"), SourceReader.splitLines("a\nb\r\nc\rd"));
            assertEquals(list("a"), SourceReader.splitLines("a\n"));
            assertEquals(list("a"), SourceReader.splitLines("a\r\n"));
            assertEquals(list("a"), SourceReader.splitLines("a\r"));
            assertEquals(List.of(), SourceReader.splitLines(""));
            assertEquals(list("", "", "a", ""), SourceReader.splitLines("\n\na\n\n"));
        });
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("empty script result", () -> {
            RunResult result = runScript("", "min");
            assertEquals("", result.output());
            assertEquals(0, result.size());
            assertEquals(0, result.operations());
            assertEquals(List.of(), result.entries());
            assertEquals(0, result.capacity());
            assertEquals(0, result.peakSize());
        });
        check("basic min sequence output", () -> {
            RunResult result = runScript("push 30 c\npush 10 a\npush 50 e\npush 20 b\n"
                    + "size\nempty\npeek\ncontains 20\ncontains 99\npop\npop\nsize\n", "min");
            assertEquals("4\nfalse\n10=a\ntrue\nfalse\n10=a\n20=b\n2\n", result.output());
            assertEquals(2, result.size());
            assertEquals(4, result.pushes());
            assertEquals(2, result.pops());
            assertEquals(List.of(new KeyValue("30", "c"), new KeyValue("50", "e")),
                    result.entries());
            assertEquals(4, result.peakSize());
            assertEquals(8, result.capacity());
            assertEquals(1L, result.reallocations());
        });
        check("basic max sequence output", () -> {
            RunResult result = runScript("push 30 c\npush 10 a\npush 50 e\npeek\npop\npop\nsize\n",
                    "max");
            assertEquals("50=e\n50=e\n30=c\n1\n", result.output());
            assertEquals("max", result.variant());
        });
        check("empty size and clear", () -> {
            RunResult result = runScript("empty\nsize\nclear\nempty\ndump\n", "min");
            assertEquals("true\n0\ntrue\n", result.output());
        });
        check("pop empty is runtime error", () -> {
            assertScriptError(() -> runScript("push a 1\nsize\npop\npop\n", "min"), 4, 1,
                    "heap is empty.");
        });
        check("peek empty is runtime error", () -> {
            assertScriptError(() -> runScript("\n  peek", "min"), 2, 3, "heap is empty.");
        });
        check("delete missing is runtime error", () -> {
            assertScriptError(() -> runScript("push a 1\ndelete zz\n", "min"), 2, 1,
                    "key 'zz' not found.");
        });
        check("delete then sort", () -> {
            RunResult result = runScript("push 5 e\npush 1 a\npush 4 d\npush 2 b\npush 3 c\n"
                    + "delete 3\ndelete 1\nsort\nsize\n", "min");
            assertEquals("2=b\n4=d\n5=e\n3\n", result.output());
            assertEquals(2, result.deletes());
        });
        check("clear keeps peak capacity counters", () -> {
            RunResult result = runScript("push a 1\npush b 2\nclear\nsize\nempty\npush c 3\nsize\n",
                    "min");
            assertEquals("0\ntrue\n1\n", result.output());
            assertEquals(1, result.size());
            assertEquals(2, result.peakSize());
            assertEquals(8, result.capacity());
            assertEquals(1L, result.reallocations());
            assertEquals(List.of(new KeyValue("c", "3")), result.entries());
        });
        check("build sets contents and counts", () -> {
            RunResult result = runScript("push old x\nbuild 9=i 4=d 7=g 1=a 8=h 5=e 3=c\n"
                    + "size\npeek\nsort\npop\npop\nsize\n", "min");
            assertEquals("7\n1=a\n1=a\n3=c\n4=d\n5=e\n7=g\n8=h\n9=i\n1=a\n3=c\n5\n",
                    result.output());
            assertEquals(1, result.builds());
            assertEquals(1, result.pushes());
            assertEquals(2, result.pops());
            assertEquals(7, result.peakSize());
        });
        check("build replaces previous contents", () -> {
            RunResult result = runScript("build b=2 a=1 c=3\nsize\nbuild x=9\nsize\npeek\n", "min");
            assertEquals("3\n1\nx=9\n", result.output());
            assertEquals(2, result.builds());
        });
        check("dump via engine", () -> {
            RunResult result = runScript("push b 2\npush a 1\npush c 3\ndump\nclear\ndump\n", "min");
            assertEquals("0: a=1\n  1: b=2\n  2: c=3\n", result.output());
        });
        check("dump tree shape", () -> {
            RunResult result = runScript("build 30=c 10=a 50=e 20=b 40=d\ndump\n", "min");
            assertEquals("0: 10=a\n  1: 20=b\n    3: 30=c\n    4: 40=d\n  2: 50=e\n",
                    result.output());
        });
        check("unicode key order via engine", () -> {
            RunResult result = runScript("push 👋 w\npush 안녕 h\npush a x\npush \uE000 p\nsort\n",
                    "min");
            assertEquals("a=x\n안녕=h\n\uE000=p\n👋=w\n", result.output());
        });
        check("fifo ties via engine", () -> {
            RunResult result = runScript("push k first\npush k second\npush k third\nsort\n"
                    + "pop\npop\npop\n", "min");
            assertEquals("k=first\nk=second\nk=third\nk=first\nk=second\nk=third\n",
                    result.output());
        });
        check("sort non destructive via engine", () -> {
            RunResult result = runScript("push b 2\npush a 1\nsort\nsize\npop\npop\n", "min");
            assertEquals("a=1\nb=2\n2\na=1\nb=2\n", result.output());
            assertEquals(1, result.sorts());
        });
        check("sort on empty prints nothing", () -> {
            RunResult result = runScript("sort\nsize\n", "min");
            assertEquals("0\n", result.output());
            assertEquals(1, result.sorts());
        });
        check("operations counts all commands", () -> {
            RunResult result = runScript("push a 1\npeek\ncontains a\nsize\nempty\nsort\ndump\n"
                    + "delete a\nsize\n", "min");
            assertEquals(9, result.operations());
            assertEquals("a=1\ntrue\n1\nfalse\na=1\n0: a=1\n0\n", result.output());
        });
        check("runtime error position after korean line", () -> {
            assertScriptError(() -> runScript("\tdelete 없는키", "min"), 1, 2,
                    "key '없는키' not found.");
        });
        check("format helpers", () -> {
            assertEquals("[]", Engine.formatEntries(List.of()));
            assertEquals("[a=1, b=2]", Engine.formatEntries(List.of(new KeyValue("a", "1"),
                    new KeyValue("b", "2"))));
            assertEquals("[k=, k=a=b]", Engine.formatEntries(List.of(new KeyValue("k", ""),
                    new KeyValue("k", "a=b"))));
        });
        check("peak size tracks largest intermediate", () -> {
            RunResult result = runScript("push a 1\npush b 2\npush c 3\npop\npop\npush d 4\nsize\n",
                    "min");
            assertEquals(3, result.peakSize());
            assertEquals(2, result.size());
        });
        check("engine sift counters after three pushes", () -> {
            RunResult result = runScript("push 2 b\npush 3 c\npush 1 a\n", "min");
            assertEquals(3L, result.siftUps());
            assertEquals(1L, result.swaps());
            assertEquals(2L, result.comparisons());
            assertEquals(0L, result.siftDowns());
        });
        check("engine dump after arbitrary delete", () -> {
            RunResult result = runScript("push b 2\npush a 1\npush c 3\ndelete b\ndump\n",
                    "min");
            assertEquals("0: a=1\n  1: c=3\n", result.output());
        });
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("key width is twenty", () -> assertEquals(20, Report.KEY_WIDTH));
        check("stats row order and shape", () -> {
            RunResult result = runScript("push b 2\npush a 1\npush c 3\npeek\npop\nsort\n", "min");
            String text = Report.renderStats(result);
            List<String> names = new ArrayList<>();
            for (String line : text.split("\n", -1)) {
                if (!line.isEmpty()) {
                    names.add(line.substring(0, Report.KEY_WIDTH).stripTrailing());
                }
            }
            assertEquals(list("variant", "size", "peakSize", "capacity", "operations", "pushes",
                    "pops", "deletes", "builds", "sorts", "comparisons", "swaps", "siftUps",
                    "siftDowns", "reallocations", "entries"), names);
            assertTrue(text.endsWith("\n"), "stats ends with newline");
        });
        check("stats alignment two spaces after key column", () -> {
            String text = Report.renderStats(runScript("push a 1\n", "min"));
            for (String line : text.split("\n", -1)) {
                if (line.isEmpty()) {
                    continue;
                }
                assertTrue(line.length() >= Report.KEY_WIDTH + 2, "short row");
                assertEquals("  ", line.substring(Report.KEY_WIDTH, Report.KEY_WIDTH + 2));
            }
        });
        check("stats values match result", () -> {
            RunResult result = runScript("push 30 c\npush 20 b\npush 10 a\npop\ndelete 20\n"
                    + "build 5=e 1=a 3=c\nsort\n", "max");
            String text = Report.renderStats(result);
            java.util.Map<String, String> rows = new java.util.LinkedHashMap<>();
            for (String line : text.split("\n")) {
                rows.put(line.substring(0, Report.KEY_WIDTH).strip(),
                        line.substring(Report.KEY_WIDTH).strip());
            }
            assertEquals("max", rows.get("variant"));
            assertEquals(Integer.toString(result.size()), rows.get("size"));
            assertEquals(Integer.toString(result.peakSize()), rows.get("peakSize"));
            assertEquals(Integer.toString(result.capacity()), rows.get("capacity"));
            assertEquals("7", rows.get("operations"));
            assertEquals("3", rows.get("pushes"));
            assertEquals("1", rows.get("pops"));
            assertEquals("1", rows.get("deletes"));
            assertEquals("1", rows.get("builds"));
            assertEquals("1", rows.get("sorts"));
            assertEquals(Long.toString(result.comparisons()), rows.get("comparisons"));
            assertEquals(Long.toString(result.swaps()), rows.get("swaps"));
            assertEquals(Long.toString(result.siftUps()), rows.get("siftUps"));
            assertEquals(Long.toString(result.siftDowns()), rows.get("siftDowns"));
            assertEquals(Long.toString(result.reallocations()), rows.get("reallocations"));
            assertEquals("[5=e, 1=a, 3=c]", rows.get("entries"));
        });
        check("empty heap report", () -> {
            String text = Report.renderStats(runScript("", "min"));
            java.util.Map<String, String> rows = new java.util.LinkedHashMap<>();
            for (String line : text.split("\n")) {
                rows.put(line.substring(0, Report.KEY_WIDTH).strip(),
                        line.substring(Report.KEY_WIDTH).strip());
            }
            assertEquals("0", rows.get("size"));
            assertEquals("0", rows.get("capacity"));
            assertEquals("[]", rows.get("entries"));
        });
        check("json quote escapes", () -> {
            assertEquals("\"\\u0000\"", Report.jsonQuote("\0"));
            assertEquals("\"\\u001f\"", Report.jsonQuote("\u001f"));
            assertEquals("\"\\n\\r\\t\\b\\f\"", Report.jsonQuote("\n\r\t\b\f"));
            assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c"));
            assertEquals("\"안녕\"", Report.jsonQuote("안녕"));
        });
        check("json report fields and newline", () -> {
            RunResult result = runScript("push b 2\npush a 1\npeek\npop\nsort\n", "max");
            String text = Report.renderJson(result);
            assertTrue(text.startsWith("{\n"), "json starts with brace");
            assertTrue(text.endsWith("}\n"), "json ends with newline");
            assertTrue(text.contains("  \"variant\": \"max\",\n"), "variant line");
            assertTrue(text.contains("  \"size\": 1,\n"), "size line");
            assertTrue(text.contains("  \"operations\": 5,\n"), "operations line");
            assertTrue(text.contains("  \"entries\": [{\"key\": \"a\", \"value\": \"1\"}]\n"),
                    "entries line: " + text);
        });
        check("json empty entries array", () -> {
            String text = Report.renderJson(runScript("", "min"));
            assertTrue(text.contains("  \"entries\": []\n"), "empty entries");
        });
        check("json unicode kept readable", () -> {
            String text = Report.renderJson(runScript("push 안녕 세상\npush 👋 반가워\n", "min"));
            assertTrue(text.contains("{\"key\": \"안녕\", \"value\": \"세상\"}"), "korean kept");
            assertTrue(text.contains("{\"key\": \"👋\", \"value\": \"반가워\"}"), "emoji kept");
        });
        check("json nul key escaped", () -> {
            String text = Report.renderJson(runScript("push a\0b v\n", "min"));
            assertTrue(text.contains("\"key\": \"a\\u0000b\""), "nul escaped: " + text);
        });
        check("stats entries keep nul key", () -> {
            String text = Report.renderStats(runScript("push a\0b v\n", "min"));
            assertTrue(text.contains("entries               [a\0b=v]\n"),
                    "nul key kept in stats entries");
        });
    }

    // -- CLI usage ----------------------------------------------------------

    private static void cliUsageChecks() {
        check("cli defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertEquals("min", options.variant());
            assertTrue(!options.asJson() && !options.asStats() && !options.wantHelp(),
                    "flags default off");
        });
        check("cli variant forms", () -> {
            assertEquals("max", Cli.parseArgs(new String[] {"--variant", "max"}).variant());
            assertEquals("max", Cli.parseArgs(new String[] {"--variant=max"}).variant());
            assertEquals("max", Cli.parseArgs(new String[] {"-v", "max"}).variant());
            assertEquals("min", Cli.parseArgs(new String[] {"-v", "max", "-v", "min"}).variant());
        });
        check("cli options after file and double dash", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.heap", "--stats",
                    "--variant=max"});
            assertEquals("script.heap", options.file());
            assertEquals("max", options.variant());
            assertTrue(options.asStats(), "stats flag");
            Cli.Options dashed = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", dashed.file());
            assertTrue(!dashed.asStats(), "flag not parsed after --");
        });
        check("cli dash means stdin and help skips validation", () -> {
            assertEquals("-", Cli.parseArgs(new String[] {"-"}).file());
            Cli.Options options = Cli.parseArgs(new String[] {"--variant", "nope", "--help", "a",
                    "b"});
            assertTrue(options.wantHelp(), "help wins");
        });
        check("cli unknown option", () -> {
            assertThrows(Cli.UsageException.class, "unknown option '--bogus'.",
                    () -> Cli.parseArgs(new String[] {"--bogus"}));
            assertThrows(Cli.UsageException.class, "unknown option '-x'.",
                    () -> Cli.parseArgs(new String[] {"-x"}));
        });
        check("cli variant missing value", () -> {
            assertThrows(Cli.UsageException.class, "option '-v' requires a value.",
                    () -> Cli.parseArgs(new String[] {"-v"}));
            assertThrows(Cli.UsageException.class, "option '--variant' requires a value.",
                    () -> Cli.parseArgs(new String[] {"--variant"}));
        });
        check("cli invalid variant", () -> {
            assertThrows(Cli.UsageException.class,
                    "invalid variant 'median': expected 'min' or 'max'.",
                    () -> Cli.parseArgs(new String[] {"--variant", "median"}));
            assertThrows(Cli.UsageException.class,
                    "invalid variant 'MIN': expected 'min' or 'max'.",
                    () -> Cli.parseArgs(new String[] {"--variant", "MIN"}));
            assertThrows(Cli.UsageException.class,
                    "invalid variant '': expected 'min' or 'max'.",
                    () -> Cli.parseArgs(new String[] {"--variant="}));
        });
        check("cli too many files and conflicting output modes", () -> {
            assertThrows(Cli.UsageException.class, "expected at most one input file, got 3.",
                    () -> Cli.parseArgs(new String[] {"a.heap", "b.heap", "c.heap"}));
            assertThrows(Cli.UsageException.class,
                    "options '--json' and '--stats' cannot be used together.",
                    () -> Cli.parseArgs(new String[] {"--json", "--stats"}));
        });
        check("cli usage text", () -> {
            assertTrue(Cli.USAGE.startsWith("Usage: heapops [options] [FILE]\n"), "usage first line");
            assertTrue(Cli.USAGE.contains("  -v, --variant NAME  heap variant: min (default) or max\n"),
                    "variant help line");
            assertTrue(Cli.USAGE.contains("Commands: push K V, pop, peek, size, empty, clear, "
                    + "contains K, delete K,\nbuild K=V ..., sort, dump.\n"), "commands help line");
        });
    }

    // -- CLI runs -----------------------------------------------------------

    private static void cliRunChecks() throws Exception {
        check("cli help text and status", () -> {
            for (String flag : list("-h", "--help")) {
                CliResult r = runCli(new String[] {flag}, "");
                assertEquals(0, r.status());
                assertEquals(Cli.USAGE, r.out());
                assertEquals("", r.err());
            }
        });
        check("cli basic file run", () -> {
            Path path = writeFile("basic.heap", "push b 2\npush a 1\npeek\nsize\npop\npop\n");
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(0, r.status());
            assertEquals("a=1\n2\na=1\nb=2\n", r.out());
            assertEquals("", r.err());
        });
        check("cli max variant file run", () -> {
            Path path = writeFile("max.heap", "push b 2\npush a 1\npush c 3\npeek\nsort\n");
            CliResult max = runCli(new String[] {"--variant", "max", path.toString()}, "");
            assertEquals(0, max.status());
            assertEquals("c=3\nc=3\nb=2\na=1\n", max.out());
            CliResult min = runCli(new String[] {"--variant=min", path.toString()}, "");
            assertEquals("a=1\na=1\nb=2\nc=3\n", min.out());
        });
        check("cli stdin default and dash", () -> {
            for (String[] args : new String[][] {{}, {"-"}}) {
                CliResult r = runCli(args, "push x 9\npop\n");
                assertEquals(0, r.status());
                assertEquals("x=9\n", r.out());
                assertEquals("", r.err());
            }
        });
        check("cli options after file", () -> {
            Path path = writeFile("opts.heap", "push a 1\n");
            CliResult r = runCli(new String[] {path.toString(), "--stats"}, "");
            assertEquals(0, r.status());
            assertTrue(r.out().contains("variant               min\n"), "stats variant row");
        });
        check("cli crlf cr bom input", () -> {
            byte[] bom = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            byte[] tail = "push b 2\r\npush a 1\rsize\n".getBytes(StandardCharsets.UTF_8);
            byte[] data = new byte[bom.length + tail.length];
            System.arraycopy(bom, 0, data, 0, bom.length);
            System.arraycopy(tail, 0, data, bom.length, tail.length);
            Path path = writeFile("eol.heap", data);
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(0, r.status());
            assertEquals("2\n", r.out());
            assertEquals("", r.err());
        });
        check("cli script error message format", () -> {
            Path path = writeFile("err.heap", "push a 1\n  delete nope\n");
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: " + path + ": line 2, column 3: key 'nope' not found.\n", r.err());
        });
        check("cli script error names stdin", () -> {
            CliResult r = runCli(new String[0], "pop\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 1, column 1: heap is empty.\n", r.err());
        });
        check("cli syntax error beats earlier runtime error", () -> {
            CliResult r = runCli(new String[0], "pop\nbogus\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n", r.err());
        });
        check("cli failed run prints nothing on stdout", () -> {
            CliResult r = runCli(new String[0], "push a 1\npop\npop\nsize\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertTrue(r.err().startsWith("Error: <stdin>: line 3, column 1:"), "error position");
        });
        check("cli runtime error position after korean", () -> {
            CliResult r = runCli(new String[0], "push 안녕 세상\n\t delete 없는키\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 2, column 3: key '없는키' not found.\n", r.err());
        });
        check("cli build syntax error column", () -> {
            CliResult r = runCli(new String[0], "build a=1 bad\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 1, column 11: invalid build entry 'bad': "
                    + "expected KEY=VALUE.\n", r.err());
        });
        check("cli usage error format", () -> {
            CliResult r = runCli(new String[] {"--bogus"}, "");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'heapops --help' for more information.\n", r.err());
        });
        check("cli invalid variant usage error", () -> {
            CliResult r = runCli(new String[] {"--variant", "tree"}, "");
            assertEquals(2, r.status());
            assertEquals("Error: invalid variant 'tree': expected 'min' or 'max'.\n"
                    + "Try 'heapops --help' for more information.\n", r.err());
        });
        check("cli stats mode", () -> {
            CliResult r = runCli(new String[] {"--stats", "--variant", "max"},
                    "push b 2\npush a 1\n");
            assertEquals(0, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().contains("variant               max\n"), "variant row");
            assertTrue(r.out().contains("size                  2\n"), "size row");
            assertTrue(r.out().contains("entries               [b=2, a=1]\n"), "entries row");
        });
        check("cli json mode", () -> {
            CliResult r = runCli(new String[] {"--json"}, "push b 2\npush a 1\n");
            assertEquals(0, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().startsWith("{\n"), "starts with brace");
            assertTrue(r.out().contains("  \"variant\": \"min\",\n"), "variant field");
            assertTrue(r.out().endsWith("}\n"), "ends with newline");
        });
        check("cli missing file with stats still input error", () -> {
            CliResult r = runCli(new String[] {"--stats", tempDir.resolve("none.heap").toString()},
                    "");
            assertEquals(3, r.status());
            assertTrue(r.err().contains("cannot read"), "cannot read message");
        });
        check("cli build missing argument error", () -> {
            CliResult r = runCli(new String[0], "build\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 1, column 6: build requires at least one "
                    + "argument.\n", r.err());
        });
        check("cli empty stdin success", () -> {
            CliResult r = runCli(new String[0], "");
            assertEquals(0, r.status());
            assertEquals("", r.out());
            assertEquals("", r.err());
        });
        check("cli json stats conflict has no side effects", () -> {
            CliResult r = runCli(new String[] {"--json", "--stats"}, "push a 1\n");
            assertEquals(2, r.status());
            assertEquals("", r.out());
            assertTrue(r.err().contains("cannot be used together"), "conflict message");
        });
    }

    // -- CLI input errors ---------------------------------------------------

    private static void cliInputErrorChecks() throws Exception {
        check("cli missing file", () -> {
            Path missing = tempDir.resolve("missing.heap");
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
            Path path = writeFile("bad.heap", new byte[] {'p', 'u', 's', 'h', ' ', 'a', ' ', '1',
                    '\n', (byte) 0xFF, '\n'});
            CliResult r = runCli(new String[] {path.toString()}, "");
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 9).\n", r.err());
        });
        check("cli invalid utf8 stdin", () -> {
            CliResult r = runCli(new String[0], new byte[] {'s', 'i', 'z', 'e', '\n',
                    (byte) 0x80});
            assertEquals(3, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 5).\n", r.err());
        });
        check("cli invalid utf8 offset after korean", () -> {
            byte[] prefix = "push 안녕 세상\n".getBytes(StandardCharsets.UTF_8);
            byte[] data = Arrays.copyOf(prefix, prefix.length + 2);
            data[data.length - 2] = (byte) 0xEA;
            data[data.length - 1] = (byte) 0xB0;
            CliResult r = runCli(new String[0], data);
            assertEquals(3, r.status());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset " + prefix.length
                    + ").\n", r.err());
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
