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
 * Day 9 — tests for FNV-1a hashing, both hash table strategies, the parser,
 * the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out HashOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class HashOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private HashOpsTest() {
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
        tempDir = Files.createTempDirectory("hashops-test-");
        hashingChecks();
        chainingChecks();
        probingChecks();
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
            if (e.line() != line || e.column() != column
                    || !message.equals(e.getMessage())) {
                throw new AssertionError("expected line " + line + ", column " + column
                        + ", <" + message + "> but got line " + e.line() + ", column "
                        + e.column() + ", <" + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected ScriptException but got " + thrown);
        }
        throw new AssertionError("expected ScriptException to be thrown");
    }

    private static void reportResults() {
        if (failures.isEmpty()) {
            System.out.println(passed + " checks passed.");
        } else {
            for (String failure : failures) {
                System.err.println("FAIL: " + failure);
            }
            System.out.println(passed + " passed, " + failures.size() + " failed.");
            System.exit(1);
        }
    }

    // -- helpers ------------------------------------------------------------

    private static RunResult runOn(String strategy, Integer capacity, String... lines)
            throws ScriptException {
        return Engine.execute(ScriptParser.parse(Arrays.asList(lines)), strategy, capacity);
    }

    private static RunResult run(String... lines) throws ScriptException {
        return runOn("chaining", null, lines);
    }

    /** Finds {@code count} distinct short keys whose home bucket is {@code bucket}. */
    private static List<String> keysInBucket(int bucket, int capacity, int count) {
        List<String> found = new ArrayList<>();
        int index = 0;
        while (found.size() < count) {
            String key = "k" + index;
            if ((Hashing.fnv1a64(key) & (capacity - 1)) == bucket) {
                found.add(key);
            }
            index++;
        }
        return found;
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

    private static CliResult runCli(String[] args) {
        return runCli(args, new byte[0]);
    }

    private static Path writeBytes(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        if (path.getParent() != null) {
            Files.createDirectories(path.getParent());
        }
        Files.write(path, data);
        return path;
    }

    private static Path writeText(String name, String text) throws IOException {
        return writeBytes(name, text.getBytes(StandardCharsets.UTF_8));
    }

    // -- hashing ------------------------------------------------------------

    private static void hashingChecks() {
        check("empty key hash is offset basis", () ->
                assertEquals(Hashing.FNV_OFFSET_BASIS, Hashing.fnv1a64("")));
        check("hash of a", () -> assertEquals(0xaf63dc4c8601ec8cL, Hashing.fnv1a64("a")));
        check("hash of b", () -> assertEquals(0xaf63df4c8601f1a5L, Hashing.fnv1a64("b")));
        check("hash of foobar", () ->
                assertEquals(0x85944171f73967e8L, Hashing.fnv1a64("foobar")));
        check("korean hash uses utf8 bytes", () ->
                assertEquals("c350dc13bddecc69", Hashing.formatHash(Hashing.fnv1a64("안녕"))));
        check("format zero", () ->
                assertEquals("0000000000000000", Hashing.formatHash(0L)));
        check("format lowercase padded", () ->
                assertEquals("0000000000abcdef", Hashing.formatHash(0xabcdefL)));
        check("format all ones", () ->
                assertEquals("ffffffffffffffff", Hashing.formatHash(-1L)));
        check("code point order ascii", () ->
                assertTrue(Hashing.compareCodePoints("A", "a") < 0, "A < a"));
        check("code point order prefix", () ->
                assertTrue(Hashing.compareCodePoints("ab", "abc") < 0, "ab < abc"));
        check("code point order equal", () ->
                assertEquals(0, Hashing.compareCodePoints("안녕", "안녕")));
        check("code point order supplementary above bmp", () -> {
            assertTrue(Hashing.compareCodePoints("안", "\ufffd") < 0, "안 < U+FFFD");
            assertTrue(Hashing.compareCodePoints("\ufffd", "👋") < 0, "U+FFFD < 👋");
        });
    }

    // -- chaining -----------------------------------------------------------

    private static void chainingChecks() {
        check("chaining new table empty", () -> {
            ChainingTable table = new ChainingTable(8);
            assertEquals("chaining", table.strategyName());
            assertEquals(8, table.capacity());
            assertEquals(0, table.size());
            assertEquals(0, table.bucketsUsed());
            assertEquals(List.of(), table.entriesSorted());
            assertEquals(List.of(), table.dumpLines());
            assertEquals(null, table.tombstones());
            assertEquals(null, table.maxProbe());
        });

        check("chaining put get overwrite", () -> {
            ChainingTable table = new ChainingTable(8);
            assertTrue(!table.put("a", "1"), "new key returns false");
            assertTrue(table.put("a", "2"), "overwrite returns true");
            assertEquals(1, table.size());
            assertEquals("2", table.get("a"));
            assertEquals(List.of(new HashTable.Entry("a", "2")), table.entriesSorted());
        });

        check("chaining has and delete", () -> {
            ChainingTable table = new ChainingTable(8);
            table.put("a", "1");
            assertTrue(table.has("a"), "has a");
            assertTrue(!table.has("b"), "has b false");
            table.delete("a");
            assertEquals(0, table.size());
            assertEquals(List.of(), table.entriesSorted());
            assertEquals(0, table.bucketsUsed());
        });

        check("chaining get missing message", () ->
                assertThrows(TableException.class, "key 'nope' not found.",
                        () -> new ChainingTable(8).get("nope")));
        check("chaining delete missing message", () -> {
            ChainingTable table = new ChainingTable(8);
            assertThrows(TableException.class, "key 'ghost' not found.",
                    () -> table.delete("ghost"));
        });

        check("chaining prepends and dumps", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(2, 4, 3);
            for (int i = 0; i < keys.size(); i++) {
                table.put(keys.get(i), Integer.toString(i));
            }
            assertEquals(3, table.maxChain());
            assertEquals(1, table.bucketsUsed());
            assertEquals(List.of("2: " + keys.get(2) + "=2 -> " + keys.get(1) + "=1 -> "
                    + keys.get(0) + "=0"), table.dumpLines());
        });

        check("chaining probe counts", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(0, 4, 4);
            table.put(keys.get(0), "a");
            assertEquals(0L, table.probes());
            table.put(keys.get(1), "b");
            assertEquals(1L, table.probes());
            table.put(keys.get(2), "c");
            assertEquals(3L, table.probes());
            assertEquals("c", table.get(keys.get(2)));
            assertEquals(4L, table.probes());
            assertEquals("a", table.get(keys.get(0)));
            assertEquals(7L, table.probes());
            assertTrue(table.has(keys.get(1)), "has k1");
            assertEquals(9L, table.probes());
            assertTrue(!table.has(keys.get(3)), "has absent key");
            assertEquals(12L, table.probes());
        });

        check("chaining collisions counted", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(1, 4, 3);
            table.put(keys.get(0), "v0");
            assertEquals(0, table.collisions());
            table.put(keys.get(1), "v1");
            assertEquals(1, table.collisions());
            table.put(keys.get(2), "v2");
            assertEquals(2, table.collisions());
            table.put(keys.get(1), "w1");
            assertEquals(2, table.collisions());
        });

        check("chaining delete middle of chain", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(3, 4, 3);
            for (int i = 0; i < keys.size(); i++) {
                table.put(keys.get(i), Integer.toString(i));
            }
            table.delete(keys.get(1));
            assertEquals(3, table.maxChain());
            assertEquals(2, table.size());
            assertEquals(List.of("3: " + keys.get(2) + "=2 -> " + keys.get(0) + "=0"),
                    table.dumpLines());
            assertEquals("0", table.get(keys.get(0)));
            assertEquals("2", table.get(keys.get(2)));
        });

        check("chaining delete head and tail", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(2, 4, 2);
            table.put(keys.get(0), "a");
            table.put(keys.get(1), "b");
            table.delete(keys.get(1));
            assertEquals(List.of("2: " + keys.get(0) + "=a"), table.dumpLines());
            table.delete(keys.get(0));
            assertEquals(List.of(), table.dumpLines());
        });

        check("chaining maxChain is historical", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(0, 4, 3);
            for (String key : keys) {
                table.put(key, "v");
            }
            for (String key : keys) {
                table.delete(key);
            }
            table.clear();
            assertEquals(3, table.maxChain());
        });

        check("chaining growth at three quarters", () -> {
            ChainingTable table = new ChainingTable(4);
            table.put("a", "1");
            table.put("b", "2");
            table.put("c", "3");
            assertEquals(4, table.capacity());
            assertEquals(0, table.resizes());
            table.put("d", "4");
            assertEquals(8, table.capacity());
            assertEquals(1, table.resizes());
            for (String key : List.of("a", "b", "c", "d")) {
                assertTrue(table.has(key), "has " + key);
            }
        });

        check("chaining overwrite never resizes", () -> {
            ChainingTable table = new ChainingTable(4);
            for (int i = 0; i < 3; i++) {
                table.put("k" + i, "v");
            }
            table.put("k0", "w");
            assertEquals(4, table.capacity());
            assertEquals(0, table.resizes());
            assertEquals("w", table.get("k0"));
        });

        check("chaining second growth at 7th entry", () -> {
            ChainingTable table = new ChainingTable(4);
            for (int i = 0; i < 6; i++) {
                table.put("k" + i, Integer.toString(i));
            }
            assertEquals(8, table.capacity());
            assertEquals(1, table.resizes());
            table.put("k6", "6");
            assertEquals(16, table.capacity());
            assertEquals(2, table.resizes());
        });

        check("chaining rehash preserves chain order rule", () -> {
            ChainingTable table = new ChainingTable(4);
            List<String> keys = keysInBucket(1, 4, 3);
            for (String key : keys) {
                table.put(key, key.toUpperCase());
            }
            String fourth = null;
            int index = 0;
            while (fourth == null) {
                String candidate = "z" + index;
                if ((Hashing.fnv1a64(candidate) & 3) != 1) {
                    fourth = candidate;
                }
                index++;
            }
            table.put(fourth, fourth.toUpperCase());
            assertEquals(8, table.capacity());
            assertEquals(1, table.resizes());
            for (String key : keys) {
                assertTrue(table.has(key), "has " + key);
            }
            assertTrue(table.has(fourth), "has fourth");
            assertEquals(3, table.maxChain());
            // Rehash walks the old chain head-to-tail and prepends each node to
            // its new bucket, then the fourth key is prepended to its bucket.
            String[] lines = new String[8];
            for (int i = keys.size() - 1; i >= 0; i--) {
                String key = keys.get(i);
                int bucket = (int) (Hashing.fnv1a64(key) & 7);
                String item = key + "=" + key.toUpperCase();
                lines[bucket] = lines[bucket] == null ? item : item + " -> " + lines[bucket];
            }
            int fourthBucket = (int) (Hashing.fnv1a64(fourth) & 7);
            String fourthItem = fourth + "=" + fourth.toUpperCase();
            lines[fourthBucket] = lines[fourthBucket] == null
                    ? fourthItem : fourthItem + " -> " + lines[fourthBucket];
            List<String> expected = new ArrayList<>();
            for (int i = 0; i < 8; i++) {
                if (lines[i] != null) {
                    expected.add(i + ": " + lines[i]);
                }
            }
            assertEquals(expected, table.dumpLines());
        });

        check("chaining 100 entries growth and delete", () -> {
            ChainingTable table = new ChainingTable(4);
            for (int i = 0; i < 100; i++) {
                table.put("key" + i, "value" + i);
            }
            assertEquals(100, table.size());
            assertEquals(6, table.resizes());
            for (int i = 0; i < 100; i++) {
                assertEquals("value" + i, table.get("key" + i));
            }
            for (int i = 0; i < 100; i += 2) {
                table.delete("key" + i);
            }
            assertEquals(50, table.size());
            for (int i = 1; i < 100; i += 2) {
                assertEquals("value" + i, table.get("key" + i));
            }
        });

        check("chaining clear keeps capacity", () -> {
            ChainingTable table = new ChainingTable(16);
            for (int i = 0; i < 5; i++) {
                table.put("k" + i, Integer.toString(i));
            }
            table.clear();
            assertEquals(0, table.size());
            assertEquals(16, table.capacity());
            assertEquals(List.of(), table.entriesSorted());
            table.put("after", "1");
            assertEquals("1", table.get("after"));
        });

        check("chaining load thousandths", () -> {
            ChainingTable table = new ChainingTable(8);
            assertEquals(0, table.loadThousandths());
            table.put("a", "1");
            assertEquals(125, table.loadThousandths());
            table.put("b", "2");
            table.put("c", "3");
            assertEquals(375, table.loadThousandths());
            ChainingTable sixteen = new ChainingTable(16);
            sixteen.put("a", "1");
            assertEquals(63, sixteen.loadThousandths());
        });

        check("chaining entries sorted by code point", () -> {
            ChainingTable table = new ChainingTable(16);
            for (String key : List.of("b", "a", "\ufffd", "👋", "안", "A", "z", "é")) {
                table.put(key, key);
            }
            List<String> keys = new ArrayList<>();
            for (HashTable.Entry entry : table.entriesSorted()) {
                keys.add(entry.key());
            }
            assertEquals(List.of("A", "a", "b", "z", "é", "안", "\ufffd", "👋"), keys);
        });

        check("chaining delete then reinsert", () -> {
            ChainingTable table = new ChainingTable(8);
            table.put("a", "1");
            table.delete("a");
            table.put("a", "2");
            assertEquals("2", table.get("a"));
            assertEquals(1, table.size());
        });
    }

    // -- probing ------------------------------------------------------------

    private static void probingChecks() {
        check("probing new table empty", () -> {
            ProbingTable table = new ProbingTable(8);
            assertEquals("probing", table.strategyName());
            assertEquals(8, table.capacity());
            assertEquals(0, table.size());
            assertEquals(0, table.bucketsUsed());
            assertEquals(List.of(), table.entriesSorted());
            assertEquals(List.of(), table.dumpLines());
            assertEquals(null, table.maxChain());
            assertEquals(0, table.tombstones());
            assertEquals(0, table.maxProbe());
        });

        check("probing put get overwrite", () -> {
            ProbingTable table = new ProbingTable(8);
            assertTrue(!table.put("a", "1"), "new key returns false");
            assertTrue(table.put("a", "2"), "overwrite returns true");
            assertEquals(1, table.size());
            assertEquals("2", table.get("a"));
        });

        check("probing get and delete missing", () -> {
            ProbingTable table = new ProbingTable(8);
            assertThrows(TableException.class, "key 'nope' not found.",
                    () -> table.get("nope"));
            assertThrows(TableException.class, "key 'ghost' not found.",
                    () -> table.delete("ghost"));
        });

        check("probing linear placement", () -> {
            ProbingTable table = new ProbingTable(4);
            List<String> keys = keysInBucket(1, 4, 3);
            for (int i = 0; i < keys.size(); i++) {
                table.put(keys.get(i), Integer.toString(i));
            }
            assertEquals(List.of("1: " + keys.get(0) + "=0", "2: " + keys.get(1) + "=1",
                    "3: " + keys.get(2) + "=2"), table.dumpLines());
            assertEquals(3, table.maxProbe());
            assertEquals(6L, table.probes());
            assertEquals(2, table.collisions());
            assertEquals(3, table.bucketsUsed());
            assertEquals(0, table.tombstones());
        });

        check("probing probe counts", () -> {
            ProbingTable table = new ProbingTable(4);
            List<String> keys = keysInBucket(0, 4, 3);
            table.put(keys.get(0), "a");
            assertEquals(1L, table.probes());
            table.put(keys.get(1), "b");
            assertEquals(3L, table.probes());
            assertEquals(2, table.maxProbe());
            assertEquals("b", table.get(keys.get(1)));
            assertEquals(5L, table.probes());
            assertTrue(!table.has(keys.get(2)), "has absent key");
            assertEquals(8L, table.probes());
            assertEquals(3, table.maxProbe());
        });

        check("probing tombstone keeps path", () -> {
            ProbingTable table = new ProbingTable(4);
            List<String> keys = keysInBucket(2, 4, 3);
            for (int i = 0; i < keys.size(); i++) {
                table.put(keys.get(i), Integer.toString(i));
            }
            table.delete(keys.get(1));
            assertEquals(2, table.size());
            assertEquals(1, table.tombstones());
            assertEquals("2", table.get(keys.get(2)));
            assertEquals(List.of("0: " + keys.get(2) + "=2", "2: " + keys.get(0) + "=0",
                    "3: <tombstone>"), table.dumpLines());
        });

        check("probing reuses first tombstone", () -> {
            ProbingTable table = new ProbingTable(4);
            List<String> keys = keysInBucket(0, 4, 2);
            table.put(keys.get(0), "a");
            table.put(keys.get(1), "b");
            table.delete(keys.get(0));
            assertEquals(List.of("0: <tombstone>", "1: " + keys.get(1) + "=b"),
                    table.dumpLines());
            table.put(keys.get(0), "again");
            assertEquals(0, table.tombstones());
            assertEquals(2, table.size());
            assertEquals(List.of("0: " + keys.get(0) + "=again", "1: " + keys.get(1) + "=b"),
                    table.dumpLines());
        });

        check("probing no collision on tombstone home", () -> {
            ProbingTable table = new ProbingTable(4);
            List<String> keys = keysInBucket(0, 4, 2);
            table.put(keys.get(0), "a");
            table.delete(keys.get(0));
            table.put(keys.get(0), "b");
            assertEquals(0, table.collisions());
        });

        check("probing tombstones count toward threshold", () -> {
            ProbingTable table = new ProbingTable(4);
            List<String> keys = keysInBucket(0, 4, 3);
            table.put(keys.get(0), "a");
            table.put(keys.get(1), "b");
            table.put(keys.get(2), "c");
            table.delete(keys.get(0));
            assertEquals(2, table.size());
            assertEquals(1, table.tombstones());
            table.put(keys.get(0), "again");
            assertEquals(8, table.capacity());
            assertEquals(1, table.resizes());
            assertEquals(0, table.tombstones());
            assertEquals(3, table.size());
        });

        check("probing clear removes tombstones", () -> {
            ProbingTable table = new ProbingTable(8);
            table.put("a", "1");
            table.delete("a");
            assertEquals(1, table.tombstones());
            table.clear();
            assertEquals(0, table.tombstones());
            assertEquals(0, table.size());
            assertEquals(List.of(), table.dumpLines());
        });

        check("probing 50 entries rehash", () -> {
            ProbingTable table = new ProbingTable(4);
            for (int i = 0; i < 50; i++) {
                table.put("key" + i, Integer.toString(i));
            }
            assertEquals(50, table.size());
            assertEquals(128, table.capacity());
            assertEquals(5, table.resizes());
            for (int i = 0; i < 50; i++) {
                assertEquals(Integer.toString(i), table.get("key" + i));
            }
            assertEquals(0, table.tombstones());
        });

        check("probing resize searches count probes", () -> {
            ProbingTable table = new ProbingTable(4);
            for (int i = 0; i < 3; i++) {
                table.put("p" + i, Integer.toString(i));
            }
            long before = table.probes();
            table.put("p3", "3");
            assertEquals(1, table.resizes());
            assertTrue(table.probes() - before >= 2, "at least two probes across resize");
        });

        check("probing entries sorted by code point", () -> {
            ProbingTable table = new ProbingTable(16);
            for (String key : List.of("b", "a", "\ufffd", "👋", "안", "A", "z", "é")) {
                table.put(key, key);
            }
            List<String> keys = new ArrayList<>();
            for (HashTable.Entry entry : table.entriesSorted()) {
                keys.add(entry.key());
            }
            assertEquals(List.of("A", "a", "b", "z", "é", "안", "\ufffd", "👋"), keys);
        });

        check("probing many entries survive growth", () -> {
            ProbingTable table = new ProbingTable(4);
            for (int i = 0; i < 100; i++) {
                table.put("key" + i, "value" + i);
            }
            for (int i = 0; i < 100; i += 2) {
                table.delete("key" + i);
            }
            assertEquals(50, table.size());
            for (int i = 1; i < 100; i += 2) {
                assertEquals("value" + i, table.get("key" + i));
            }
        });

        check("factory unknown strategy", () ->
                assertThrows(IllegalArgumentException.class, "unknown strategy 'tree'",
                        () -> Engine.makeTable("tree", null)));
    }

    // -- parsing ------------------------------------------------------------

    private static void parseChecks() {
        check("parse put", () ->
                assertEquals(Op.withPair("put", 1, 1, "name", "Ada"),
                        ScriptParser.parseLine("put name Ada", 1)));
        check("parse tabs and spaces", () ->
                assertEquals(Op.withPair("put", 2, 3, "name", "Ada"),
                        ScriptParser.parseLine("\t put\tname \t Ada  ", 2)));
        check("parse get", () ->
                assertEquals(Op.withKey("get", 1, 1, "name"),
                        ScriptParser.parseLine("get name", 1)));
        check("parse delete", () ->
                assertEquals(Op.withKey("delete", 1, 1, "name"),
                        ScriptParser.parseLine("delete name", 1)));
        check("parse has", () ->
                assertEquals(Op.withKey("has", 1, 1, "name"),
                        ScriptParser.parseLine("has name", 1)));
        check("parse hash", () ->
                assertEquals(Op.withKey("hash", 1, 1, "name"),
                        ScriptParser.parseLine("hash name", 1)));
        for (String command : List.of("size", "empty", "clear", "keys", "load", "dump")) {
            check("parse " + command, () ->
                    assertEquals(Op.plain(command, 1, 1),
                            ScriptParser.parseLine(command, 1)));
        }
        check("parse comment", () -> assertEquals(null, ScriptParser.parseLine("# put a 1", 1)));
        check("parse indented comment", () ->
                assertEquals(null, ScriptParser.parseLine("  \t# comment", 1)));
        check("parse blank", () -> assertEquals(null, ScriptParser.parseLine("", 1)));
        check("parse whitespace blank", () ->
                assertEquals(null, ScriptParser.parseLine("  \t ", 1)));
        check("parse hash inside tokens", () ->
                assertEquals(Op.withPair("put", 1, 1, "#tag", "a#b"),
                        ScriptParser.parseLine("put #tag a#b", 1)));
        check("parse hash as key", () ->
                assertEquals(Op.withKey("get", 1, 1, "#tag"),
                        ScriptParser.parseLine("get #tag", 1)));
        check("parse equals inside tokens", () ->
                assertEquals(Op.withPair("put", 1, 1, "a=b", "c=d"),
                        ScriptParser.parseLine("put a=b c=d", 1)));
        check("parse unicode tokens", () ->
                assertEquals(Op.withPair("put", 1, 1, "👋", "반가워"),
                        ScriptParser.parseLine("put 👋 반가워", 1)));

        check("unknown command position", () -> assertScriptError(
                () -> ScriptParser.parseLine("  push a 1", 1), 1, 3, "unknown command 'push'."));
        check("unknown korean command", () -> assertScriptError(
                () -> ScriptParser.parseLine("  한글명령", 4), 4, 3, "unknown command '한글명령'."));
        check("put missing two arguments", () -> assertScriptError(
                () -> ScriptParser.parseLine("put", 1), 1, 4, "put requires two arguments."));
        check("put with one argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("  put key", 2), 2, 6,
                "put requires two arguments."));
        check("put extra argument column", () -> assertScriptError(
                () -> ScriptParser.parseLine("put a b c", 1), 1, 9,
                "unexpected argument 'c'."));
        check("get missing argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("get", 1), 1, 4, "get requires an argument."));
        check("get extra argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("get a b", 1), 1, 7,
                "unexpected argument 'b'."));
        check("delete missing argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("  delete  ", 3), 3, 9,
                "delete requires an argument."));
        check("size extra argument", () -> assertScriptError(
                () -> ScriptParser.parseLine("size foo", 1), 1, 6,
                "unexpected argument 'foo'."));
        check("extra argument column in code points", () -> assertScriptError(
                () -> ScriptParser.parseLine("put 👋 값 extra", 1), 1, 9,
                "unexpected argument 'extra'."));
        check("missing argument column after emoji key", () -> assertScriptError(
                () -> ScriptParser.parseLine("  put 👋", 1), 1, 6,
                "put requires two arguments."));

        check("parse list skips comments", () -> {
            List<Op> ops = ScriptParser.parse(
                    List.of("# header", "", "put a 1", "  # note", "get a"));
            assertEquals(2, ops.size());
            assertEquals(3, ops.get(0).line());
            assertEquals(5, ops.get(1).line());
        });
        check("parse empty list", () ->
                assertEquals(0, ScriptParser.parse(List.of()).size()));
        check("parse first error stops", () -> assertScriptError(
                () -> ScriptParser.parse(List.of("put a 1", "bogus", "get")), 2, 1,
                "unknown command 'bogus'."));
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("engine put prints nothing", () -> {
            RunResult result = run("put a 1", "put b 2");
            assertEquals("", result.output());
            assertEquals(2, result.size());
        });
        check("engine get prints value", () ->
                assertEquals("1\n", run("put a 1", "get a").output()));
        check("engine overwrite value", () ->
                assertEquals("2\n", run("put a 1", "put a 2", "get a").output()));
        check("engine has output", () ->
                assertEquals("true\nfalse\n", run("put a 1", "has a", "has b").output()));
        check("engine delete prints nothing", () -> {
            RunResult result = run("put a 1", "delete a");
            assertEquals("", result.output());
            assertEquals(1, result.deletes());
        });
        check("engine size and empty", () ->
                assertEquals("0\ntrue\n1\nfalse\n",
                        run("size", "empty", "put a 1", "size", "empty").output()));
        check("engine clear", () ->
                assertEquals("0\ntrue\nfalse\n",
                        run("put a 1", "clear", "size", "empty", "has a").output()));
        check("engine keys sorted", () ->
                assertEquals("[a, b, 안녕]\n",
                        run("put b 2", "put a 1", "put 안녕 세상", "keys").output()));
        check("engine keys empty", () -> assertEquals("[]\n", run("keys").output()));
        check("engine load", () ->
                assertEquals("0.000\n0.125\n", run("load", "put a 1", "load").output()));
        check("engine hash", () ->
                assertEquals("af63dc4c8601ec8c\nc350dc13bddecc69\n",
                        run("hash a", "hash 안녕").output()));
        check("engine dump chaining", () -> {
            RunResult result = runOn("chaining", 4, "put a 1", "put 👋 2", "dump");
            assertEquals("0: 👋=2 -> a=1\n", result.output());
        });
        check("engine dump probing tombstone", () -> {
            RunResult result = runOn("probing", 4, "put a 1", "put 👋 2", "delete a",
                    "dump");
            assertEquals("0: <tombstone>\n1: 👋=2\n", result.output());
        });
        check("engine dump empty", () ->
                assertEquals("", run("dump").output()));

        check("engine both strategies same output without dump", () -> {
            String[] script = {"put name Ada", "put lang Python", "put name Grace",
                "has lang", "get name", "keys", "size", "delete lang", "has lang", "load",
                "put 안녕 세상", "get 안녕", "hash 안녕", "keys"};
            RunResult chaining = runOn("chaining", null, script);
            RunResult probing = runOn("probing", null, script);
            assertEquals(chaining.output(), probing.output());
            assertEquals(chaining.entries(), probing.entries());
            assertEquals(chaining.size(), probing.size());
        });

        check("engine counters", () -> {
            RunResult result = runOn("chaining", 8, "put a 1", "put b 2", "put a 3",
                    "has a", "has z", "get b", "delete b", "keys", "load", "dump");
            assertEquals("chaining", result.strategy());
            assertEquals(8, result.capacity());
            assertEquals(1, result.size());
            assertEquals(2, result.peakSize());
            assertEquals(10, result.operations());
            assertEquals(3, result.puts());
            assertEquals(1, result.overwrites());
            assertEquals(1, result.deletes());
            assertEquals(3, result.lookups());
            assertEquals(List.of(new HashTable.Entry("a", "3")), result.entries());
        });

        check("engine peak size is historical", () -> {
            RunResult result = run("put a 1", "put b 2", "delete a", "delete b", "size");
            assertEquals(0, result.size());
            assertEquals(2, result.peakSize());
        });

        check("engine resizes reported", () -> {
            String[] lines = new String[7];
            for (int i = 0; i < 7; i++) {
                lines[i] = "put k" + i + " " + i;
            }
            RunResult result = runOn("chaining", 4, lines);
            assertEquals(16, result.capacity());
            assertEquals(2, result.resizes());
            assertEquals(7, result.size());
        });

        check("engine chaining stats fields", () -> {
            RunResult result = runOn("chaining", 4, "put a 1", "put 👋 2");
            assertEquals(2, result.maxChain());
            assertEquals(null, result.maxProbe());
            assertEquals(null, result.tombstones());
            assertEquals(1, result.collisions());
            assertEquals(1L, result.probes());
            assertEquals(1, result.bucketsUsed());
            assertEquals(0, result.resizes());
        });

        check("engine probing stats fields", () -> {
            RunResult result = runOn("probing", 4, "put a 1", "put 👋 2");
            assertEquals(null, result.maxChain());
            assertEquals(2, result.maxProbe());
            assertEquals(0, result.tombstones());
            assertEquals(1, result.collisions());
            assertEquals(3L, result.probes());
            assertEquals(2, result.bucketsUsed());
        });

        check("engine probing tombstone stats", () -> {
            RunResult result = runOn("probing", 4, "put a 1", "put 👋 2", "delete a",
                    "put c 3");
            assertEquals(1, result.tombstones());
            assertEquals(2, result.size());
            assertEquals(2, result.bucketsUsed());
        });

        check("engine load thousandths in result", () -> {
            RunResult result = runOn("chaining", 8, "put a 1", "put b 2", "put c 3");
            assertEquals(375, result.loadThousandths());
        });

        check("engine default strategy is chaining", () -> {
            RunResult result = Engine.execute(
                    ScriptParser.parse(List.of("put a 1")), "chaining", null);
            assertEquals("chaining", result.strategy());
        });

        check("engine initial capacity argument", () ->
                assertEquals(32, runOn("probing", 32, "size").capacity()));

        check("engine get missing key", () -> assertScriptError(
                () -> run("put a 1", "  get missing"), 2, 3, "key 'missing' not found."));
        check("engine delete missing key", () -> assertScriptError(
                () -> runOn("chaining", null, "delete ghost"), 1, 1,
                "key 'ghost' not found."));
        check("engine get after delete", () -> assertScriptError(
                () -> runOn("probing", null, "put a 1", "delete a", "get a"), 3, 1,
                "key 'a' not found."));
        check("engine syntax error wins", () -> assertScriptError(
                () -> run("get missing", "bogus"), 2, 1, "unknown command 'bogus'."));
        check("engine runtime error position in code points", () -> assertScriptError(
                () -> run("  put 안녕 세상", "\t get 없는키"), 2, 3,
                "key '없는키' not found."));
        check("engine both strategies same missing message", () -> {
            assertScriptError(() -> runOn("chaining", null, "has a", "get a"), 2, 1,
                    "key 'a' not found.");
            assertScriptError(() -> runOn("probing", null, "has a", "get a"), 2, 1,
                    "key 'a' not found.");
        });

        check("engine format load factor", () -> {
            assertEquals("0.000", Engine.formatLoadFactor(0));
            assertEquals("0.125", Engine.formatLoadFactor(125));
            assertEquals("0.375", Engine.formatLoadFactor(375));
            assertEquals("0.750", Engine.formatLoadFactor(750));
            assertEquals("0.063", Engine.formatLoadFactor(63));
        });
        check("engine format keys", () -> {
            List<HashTable.Entry> entries = List.of(new HashTable.Entry("a", "1"),
                    new HashTable.Entry("b", "2"));
            assertEquals("[a, b]", Engine.formatKeys(entries));
            assertEquals("[]", Engine.formatKeys(List.of()));
        });
        check("engine format entries", () -> {
            List<HashTable.Entry> entries = List.of(new HashTable.Entry("a", "1"),
                    new HashTable.Entry("b", "2"));
            assertEquals("[a=1, b=2]", Engine.formatEntries(entries));
            assertEquals("[]", Engine.formatEntries(List.of()));
        });
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("json quote plain", () -> assertEquals("\"abc\"", Report.jsonQuote("abc")));
        check("json quote korean", () -> assertEquals("\"안녕\"", Report.jsonQuote("안녕")));
        check("json quote emoji", () -> assertEquals("\"👋\"", Report.jsonQuote("👋")));
        check("json quote slash and quote", () ->
                assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c")));
        check("json quote controls", () ->
                assertEquals("\"\\u0000\\u0001\\u001f\"", Report.jsonQuote(new String(new char[] {0, 1, 0x1f}))));
        check("json quote named escapes", () ->
                assertEquals("\"\\n\\r\\t\\b\\f\"", Report.jsonQuote("\n\r\t\b\f")));

        check("stats empty chaining exact", () -> {
            String expected = "strategy        chaining\n"
                    + "capacity        8\n"
                    + "size            0\n"
                    + "peakSize        0\n"
                    + "loadFactor      0.000\n"
                    + "operations      0\n"
                    + "puts            0\n"
                    + "overwrites      0\n"
                    + "deletes         0\n"
                    + "lookups         0\n"
                    + "resizes         0\n"
                    + "collisions      0\n"
                    + "probes          0\n"
                    + "maxChain        0\n"
                    + "maxProbe        -\n"
                    + "tombstones      -\n"
                    + "bucketsUsed     0\n"
                    + "entries         []\n";
            assertEquals(expected, Report.renderStats(runOn("chaining", null)));
        });

        check("stats empty probing exact", () -> {
            String expected = "strategy        probing\n"
                    + "capacity        8\n"
                    + "size            0\n"
                    + "peakSize        0\n"
                    + "loadFactor      0.000\n"
                    + "operations      0\n"
                    + "puts            0\n"
                    + "overwrites      0\n"
                    + "deletes         0\n"
                    + "lookups         0\n"
                    + "resizes         0\n"
                    + "collisions      0\n"
                    + "probes          0\n"
                    + "maxChain        -\n"
                    + "maxProbe        0\n"
                    + "tombstones      0\n"
                    + "bucketsUsed     0\n"
                    + "entries         []\n";
            assertEquals(expected, Report.renderStats(runOn("probing", null)));
        });

        check("stats chaining rows exact", () -> {
            RunResult result = runOn("chaining", 4, "put a 1", "put 👋 2", "put a 3",
                    "get 👋", "delete 👋", "keys");
            String expected = "strategy        chaining\n"
                    + "capacity        4\n"
                    + "size            1\n"
                    + "peakSize        2\n"
                    + "loadFactor      0.250\n"
                    + "operations      6\n"
                    + "puts            3\n"
                    + "overwrites      1\n"
                    + "deletes         1\n"
                    + "lookups         1\n"
                    + "resizes         0\n"
                    + "collisions      1\n"
                    + "probes          5\n"
                    + "maxChain        2\n"
                    + "maxProbe        -\n"
                    + "tombstones      -\n"
                    + "bucketsUsed     1\n"
                    + "entries         [a=3]\n";
            assertEquals(expected, Report.renderStats(result));
        });

        check("stats probing rows exact", () -> {
            RunResult result = runOn("probing", 4, "put a 1", "put 👋 2", "delete a",
                    "put c 3");
            String expected = "strategy        probing\n"
                    + "capacity        4\n"
                    + "size            2\n"
                    + "peakSize        2\n"
                    + "loadFactor      0.500\n"
                    + "operations      4\n"
                    + "puts            3\n"
                    + "overwrites      0\n"
                    + "deletes         1\n"
                    + "lookups         0\n"
                    + "resizes         0\n"
                    + "collisions      1\n"
                    + "probes          5\n"
                    + "maxChain        -\n"
                    + "maxProbe        2\n"
                    + "tombstones      1\n"
                    + "bucketsUsed     2\n"
                    + "entries         [c=3, 👋=2]\n";
            assertEquals(expected, Report.renderStats(result));
        });

        check("stats key column padded to 14", () -> {
            String report = Report.renderStats(runOn("chaining", null));
            for (String line : report.split("\n")) {
                assertEquals("  ", line.substring(14, 16));
            }
        });

        check("stats entries keep non ascii", () -> {
            RunResult result = runOn("chaining", null, "put 안녕 세상", "put a 1");
            assertTrue(Report.renderStats(result).contains("entries         [a=1, 안녕=세상]\n"),
                    "entries line");
        });

        check("json empty probing exact", () -> {
            String expected = "{\n"
                    + "  \"strategy\": \"probing\",\n"
                    + "  \"capacity\": 8,\n"
                    + "  \"size\": 0,\n"
                    + "  \"peakSize\": 0,\n"
                    + "  \"loadFactor\": 0.000,\n"
                    + "  \"operations\": 0,\n"
                    + "  \"puts\": 0,\n"
                    + "  \"overwrites\": 0,\n"
                    + "  \"deletes\": 0,\n"
                    + "  \"lookups\": 0,\n"
                    + "  \"resizes\": 0,\n"
                    + "  \"collisions\": 0,\n"
                    + "  \"probes\": 0,\n"
                    + "  \"maxChain\": null,\n"
                    + "  \"maxProbe\": 0,\n"
                    + "  \"tombstones\": 0,\n"
                    + "  \"bucketsUsed\": 0,\n"
                    + "  \"entries\": []\n"
                    + "}\n";
            assertEquals(expected, Report.renderJson(runOn("probing", null)));
        });

        check("json entries exact", () -> {
            RunResult result = runOn("chaining", null, "put a 1", "put 👋 2");
            String expected = "{\n"
                    + "  \"strategy\": \"chaining\",\n"
                    + "  \"capacity\": 8,\n"
                    + "  \"size\": 2,\n"
                    + "  \"peakSize\": 2,\n"
                    + "  \"loadFactor\": 0.250,\n"
                    + "  \"operations\": 2,\n"
                    + "  \"puts\": 2,\n"
                    + "  \"overwrites\": 0,\n"
                    + "  \"deletes\": 0,\n"
                    + "  \"lookups\": 0,\n"
                    + "  \"resizes\": 0,\n"
                    + "  \"collisions\": 0,\n"
                    + "  \"probes\": 0,\n"
                    + "  \"maxChain\": 1,\n"
                    + "  \"maxProbe\": null,\n"
                    + "  \"tombstones\": null,\n"
                    + "  \"bucketsUsed\": 2,\n"
                    + "  \"entries\": [\n"
                    + "    {\"key\": \"a\", \"value\": \"1\"},\n"
                    + "    {\"key\": \"👋\", \"value\": \"2\"}\n"
                    + "  ]\n"
                    + "}\n";
            assertEquals(expected, Report.renderJson(result));
        });

        check("json escapes quotes and backslashes", () -> {
            RunResult result = runOn("chaining", null, "put k a\"b\\c");
            String report = Report.renderJson(result);
            assertTrue(report.contains("\"value\": \"a\\\"b\\\\c\""), "escaped value");
        });

        check("json escapes control characters", () -> {
            RunResult result = runOn("chaining", null, "put k " + (char) 1);
            String report = Report.renderJson(result);
            assertTrue(report.contains("\"value\": \"\\u0001\""), "escaped control");
        });
    }

    // -- CLI usage ----------------------------------------------------------

    private static void cliUsageChecks() throws Exception {
        final Path script = writeText("ops.ht", "put a 1\nput b 2\nget a\n");

        check("cli help long", () -> {
            CliResult result = runCli(new String[] {"--help"});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });
        check("cli help short", () -> {
            CliResult result = runCli(new String[] {"-h"});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
        });
        check("cli help wins over invalid strategy", () -> {
            CliResult result = runCli(new String[] {"--help", "--strategy", "nope"});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
        });
        check("cli usage text", () -> {
            assertTrue(Cli.USAGE.contains("Usage: hashops [options] [FILE]"), "usage line");
            assertTrue(Cli.USAGE.contains("-s, --strategy NAME"), "strategy option");
            assertTrue(Cli.USAGE.contains("-c, --capacity N"), "capacity option");
            assertTrue(Cli.USAGE.contains("put K V, get K, delete K, has K, hash K"), "commands");
        });
        check("cli unknown option", () -> {
            CliResult result = runCli(new String[] {"--nope"});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'hashops --help' for more information.\n", result.err());
        });
        check("cli too many files", () -> {
            CliResult result = runCli(new String[] {"a.ht", "b.ht"});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: expected at most one input file, got 2.\n"
                    + "Try 'hashops --help' for more information.\n", result.err());
        });
        check("cli stats and json conflict", () -> {
            CliResult result = runCli(new String[] {"--stats", "--json", script.toString()});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: options '--json' and '--stats' cannot be used together.\n"
                    + "Try 'hashops --help' for more information.\n", result.err());
        });
        check("cli conflict wins over missing file", () -> {
            CliResult result = runCli(new String[] {"--json", "--stats", "does-not-exist.ht"});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains("cannot be used together"), "conflict message");
        });
        check("cli strategy missing value", () -> {
            CliResult result = runCli(new String[] {"--strategy"});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains("Error: option '--strategy' requires a value."),
                    "missing value");
        });
        check("cli short strategy missing value", () -> {
            CliResult result = runCli(new String[] {"-s"});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains("Error: option '-s' requires a value."),
                    "missing value");
        });
        check("cli capacity missing value", () -> {
            CliResult result = runCli(new String[] {"--capacity"});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains("Error: option '--capacity' requires a value."),
                    "missing value");
        });
        check("cli invalid strategy", () -> {
            CliResult result = runCli(new String[] {"--strategy", "tree", script.toString()});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains(
                    "Error: invalid strategy 'tree': expected 'chaining' or 'probing'."),
                    "invalid strategy");
        });
        check("cli invalid strategy case", () -> {
            CliResult result = runCli(new String[] {"--strategy=CHAINING", script.toString()});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains("Error: invalid strategy 'CHAINING'"),
                    "invalid strategy case");
        });
        for (String value : List.of("0", "1", "2", "3", "5", "6", "7", "9", "100", "abc",
                "-4", "+8", "1.5", "1048577", "2097152", "99999999999999999999", " 4", "")) {
            check("cli invalid capacity <" + value + ">", () -> {
                CliResult result = runCli(
                        new String[] {"--capacity=" + value, script.toString()});
                assertEquals(Cli.EXIT_ERROR, result.status());
                assertEquals("", result.out());
                assertEquals("Error: invalid capacity '" + value
                        + "': expected a power of two between 4 and 1048576.\n"
                        + "Try 'hashops --help' for more information.\n", result.err());
            });
        }
        for (String value : List.of("4", "8", "16", "1024", "1048576", "08")) {
            check("cli valid capacity " + value, () -> {
                CliResult result = runCli(
                        new String[] {"--capacity", value, "--stats", script.toString()});
                assertEquals(Cli.EXIT_OK, result.status());
                assertEquals("", result.err());
            });
        }
        check("cli double dash ends options", () -> {
            CliResult result = runCli(new String[] {"--stats", "--", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().startsWith("strategy"), "stats output");
        });
        check("cli repeated strategy last wins", () -> {
            CliResult result = runCli(new String[] {"--strategy", "chaining", "--strategy",
                "probing", "--stats", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().startsWith("strategy        probing\n"), "probing wins");
        });
        check("cli short options", () -> {
            CliResult result = runCli(
                    new String[] {"-s", "probing", "-c", "16", "--stats", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().contains("strategy        probing\n"), "probing row");
            assertTrue(result.out().contains("capacity        16\n"), "capacity row");
        });
        check("cli options after file", () -> {
            CliResult result = runCli(new String[] {script.toString(), "--json"});
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().contains("\"strategy\": \"chaining\""), "json output");
        });
    }

    // -- CLI runs -----------------------------------------------------------

    private static void cliRunChecks() throws Exception {
        final Path script = writeText("run.ht", "put a 1\nput b 2\nget a\n");

        check("cli default output", () -> {
            CliResult result = runCli(new String[] {script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
            assertEquals("", result.err());
        });
        check("cli default strategy chaining", () -> {
            CliResult result = runCli(new String[] {"--stats", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().startsWith("strategy        chaining\n"), "chaining row");
        });
        check("cli probing output", () -> {
            CliResult result = runCli(
                    new String[] {"--strategy", "probing", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
        });
        check("cli stats output", () -> {
            CliResult result = runCli(
                    new String[] {"--stats", "--strategy=probing", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("", result.err());
            assertTrue(result.out().contains("maxChain        -\n"), "maxChain dash");
            assertTrue(result.out().contains("entries         [a=1, b=2]\n"), "entries row");
        });
        check("cli json output", () -> {
            CliResult result = runCli(
                    new String[] {"--json", "--strategy", "chaining", script.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().contains("\"strategy\": \"chaining\""), "strategy");
            assertTrue(result.out().contains(
                    "{\"key\": \"a\", \"value\": \"1\"},"), "entry a");
            assertTrue(result.out().contains(
                    "{\"key\": \"b\", \"value\": \"2\"}\n"), "entry b");
        });
        check("cli stdin default", () -> {
            CliResult result = runCli(new String[0],
                    "put a 1\nget a\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("1\n", result.out());
        });
        check("cli stdin dash", () -> {
            CliResult result = runCli(new String[] {"-"},
                    "size\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("0\n", result.out());
        });
        check("cli stdin error names stdin", () -> {
            CliResult result = runCli(new String[] {"--stats"},
                    "get missing\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 1, column 1: key 'missing' not found.\n",
                    result.err());
        });
        check("cli script error uses file name", () -> {
            Path path = writeText("bad.ht", "put a 1\n  put onlykey\n");
            CliResult result = runCli(new String[] {path.toString()});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: " + path + ": line 2, column 6: put requires two arguments.\n",
                    result.err());
        });
        check("cli runtime error no stdout", () -> {
            Path path = writeText("late.ht", "put a 1\nget a\nget nope\n");
            CliResult result = runCli(new String[] {path.toString()});
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("line 3, column 1: key 'nope' not found."),
                    "runtime error line");
        });
        check("cli crlf and bom file", () -> {
            Path path = writeBytes("crlf.ht",
                    "\ufeffput a 1\r\nput b 2\rdump\r\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = runCli(
                    new String[] {"--strategy", "probing", path.toString()});
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("4: a=1\n5: b=2\n", result.out());
        });
        check("cli korean and emoji values", () -> {
            CliResult result = runCli(new String[] {"--json", "--strategy", "probing"},
                    "put 안녕 세상\nput 👋 반가워\nsize\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().contains("{\"key\": \"안녕\", \"value\": \"세상\"}"),
                    "korean entry");
            assertTrue(result.out().contains("{\"key\": \"👋\", \"value\": \"반가워\"}"),
                    "emoji entry");
        });
    }

    // -- CLI input errors ---------------------------------------------------

    private static void cliInputErrorChecks() throws Exception {
        try {
            check("cli missing file exit 3", () -> {
                Path missing = tempDir.resolve("missing.ht");
                CliResult result = runCli(new String[] {missing.toString()});
                assertEquals(Cli.EXIT_INPUT, result.status());
                assertEquals("", result.out());
                assertEquals("Error: cannot read '" + missing
                        + "': No such file or directory\n", result.err());
            });
            check("cli invalid utf8 file", () -> {
                Path path = writeBytes("badutf8.ht",
                        new byte[] {'p', 'u', 't', ' ', 'a', ' ', '1', '\n', (byte) 0xff,
                            '\n'});
                CliResult result = runCli(new String[] {path.toString()});
                assertEquals(Cli.EXIT_INPUT, result.status());
                assertEquals("", result.out());
                assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 8).\n",
                        result.err());
            });
            check("cli stdin invalid utf8", () -> {
                CliResult result = runCli(new String[0],
                        new byte[] {(byte) 0xed, (byte) 0xa0, (byte) 0x80, '\n'});
                assertEquals(Cli.EXIT_INPUT, result.status());
                assertEquals("", result.out());
                assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 0).\n",
                        result.err());
            });
            check("cli directory as script", () -> {
                CliResult result = runCli(new String[] {tempDir.toString()});
                assertEquals(Cli.EXIT_INPUT, result.status());
                assertTrue(result.err().startsWith("Error: cannot read '" + tempDir),
                        "directory message");
            });
        } catch (Exception e) {
            failures.add("cliInputErrorChecks setup — " + e);
        }
    }
}
