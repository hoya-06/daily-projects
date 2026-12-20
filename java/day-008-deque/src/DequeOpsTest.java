import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;

/**
 * Day 8 — tests for strict UTF-8 decoding, line splitting, the parser, both
 * deque backends, the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out DequeOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class DequeOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private DequeOpsTest() {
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
        tempDir = Files.createTempDirectory("dequeops-test-");
        decodeChecks();
        splitChecks();
        parseIndexChecks();
        parseLineChecks();
        parseScriptChecks();
        arrayBackendChecks();
        linkedBackendChecks();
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

    private static RunResult runOn(String backend, Integer limit, String... lines)
            throws ScriptException {
        return Engine.execute(ScriptParser.parse(Arrays.asList(lines)), backend, limit);
    }

    private static RunResult run(String... lines) throws ScriptException {
        return runOn("array", null, lines);
    }

    private static CliResult cli(String[] args, byte[] stdinBytes) throws IOException {
        ByteArrayOutputStream outBytes = new ByteArrayOutputStream();
        ByteArrayOutputStream errBytes = new ByteArrayOutputStream();
        PrintStream out = new PrintStream(outBytes, true, StandardCharsets.UTF_8);
        PrintStream err = new PrintStream(errBytes, true, StandardCharsets.UTF_8);
        int status = Cli.run(args, out, err, new ByteArrayInputStream(stdinBytes));
        return new CliResult(status, outBytes.toString(StandardCharsets.UTF_8),
                errBytes.toString(StandardCharsets.UTF_8));
    }

    private static CliResult cli(String[] args, String stdinText) throws IOException {
        return cli(args, stdinText.getBytes(StandardCharsets.UTF_8));
    }

    private static Path write(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.createDirectories(path.getParent());
        Files.write(path, data);
        return path;
    }

    private static Path write(String name, String text) throws IOException {
        return write(name, text.getBytes(StandardCharsets.UTF_8));
    }

    // -- decoding and splitting ---------------------------------------------

    private static void decodeChecks() {
        check("decode plain ascii", () -> assertEquals("push_back a\n",
                SourceReader.decode("push_back a\n".getBytes(StandardCharsets.UTF_8), "s.dq")));
        check("decode korean", () -> assertEquals("안녕\n",
                SourceReader.decode("안녕\n".getBytes(StandardCharsets.UTF_8), "s.dq")));
        check("decode drops one leading bom", () -> {
            byte[] data = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'd', 'u', 'm', 'p'};
            assertEquals("dump", SourceReader.decode(data, "s.dq"));
        });
        check("decode drops only one bom", () -> {
            byte[] data = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'x'};
            assertEquals("\uFEFFx", SourceReader.decode(data, "s.dq"));
        });
        check("decode invalid byte offset", () -> assertThrows(InputException.class,
                "'s.dq' is not valid UTF-8 (byte offset 3).", () -> {
                    byte[] data = new byte[] {'a', 'b', 'c', (byte) 0xFF, 'd'};
                    SourceReader.decode(data, "s.dq");
                }));
        check("decode truncated korean offset", () -> assertThrows(InputException.class,
                "'s.dq' is not valid UTF-8 (byte offset 0).", () -> {
                    byte[] korean = "가".getBytes(StandardCharsets.UTF_8);
                    SourceReader.decode(new byte[] {korean[0], korean[1]}, "s.dq");
                }));
        check("decode offset counts bytes not characters", () -> assertThrows(
                InputException.class, "'s.dq' is not valid UTF-8 (byte offset 3).", () -> {
                    byte[] korean = "가".getBytes(StandardCharsets.UTF_8);
                    byte[] data = new byte[] {korean[0], korean[1], korean[2], (byte) 0xC0};
                    SourceReader.decode(data, "s.dq");
                }));
        check("decode rejects surrogate encoding", () -> assertThrows(InputException.class,
                "'s.dq' is not valid UTF-8 (byte offset 0).", () -> {
                    byte[] data = new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80};
                    SourceReader.decode(data, "s.dq");
                }));
        check("decode rejects overlong", () -> assertThrows(InputException.class,
                "'s.dq' is not valid UTF-8 (byte offset 0).", () -> {
                    byte[] data = new byte[] {(byte) 0xC0, (byte) 0xAF};
                    SourceReader.decode(data, "s.dq");
                }));
    }

    private static void splitChecks() {
        check("split empty", () -> assertEquals(List.of(), SourceReader.splitLines("")));
        check("split single without terminator",
                () -> assertEquals(List.of("dump"), SourceReader.splitLines("dump")));
        check("split lf",
                () -> assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb\n")));
        check("split crlf",
                () -> assertEquals(List.of("a", "b"), SourceReader.splitLines("a\r\nb\r\n")));
        check("split bare cr",
                () -> assertEquals(List.of("a", "b"), SourceReader.splitLines("a\rb\r")));
        check("split mixed",
                () -> assertEquals(List.of("a", "b", "c", "d"),
                        SourceReader.splitLines("a\nb\r\nc\rd")));
        check("split keeps blank lines",
                () -> assertEquals(List.of("a", "", "b"), SourceReader.splitLines("a\n\nb\n")));
        check("split trailing terminator adds no line",
                () -> assertEquals(List.of("a"), SourceReader.splitLines("a\n")));
        check("split two terminators add one empty line",
                () -> assertEquals(List.of("a", ""), SourceReader.splitLines("a\n\n")));
    }

    // -- parsing ------------------------------------------------------------

    private static void parseIndexChecks() {
        check("index zero", () -> assertEquals(0, ScriptParser.parseIndex("0", 1, 1)));
        check("index maximum allowed", () -> assertEquals(1_000_000,
                ScriptParser.parseIndex("1000000", 1, 1)));
        check("index above maximum rejected", () -> assertThrows(ScriptException.class,
                "invalid index '1000001': expected a non-negative integer.",
                () -> ScriptParser.parseIndex("1000001", 2, 5)));
        check("index negative rejected", () -> assertThrows(ScriptException.class,
                "invalid index '-1': expected a non-negative integer.",
                () -> ScriptParser.parseIndex("-1", 1, 5)));
        check("index letters rejected", () -> assertThrows(ScriptException.class,
                "invalid index '1a': expected a non-negative integer.",
                () -> ScriptParser.parseIndex("1a", 1, 5)));
        check("index plus rejected", () -> assertThrows(ScriptException.class, null,
                () -> ScriptParser.parseIndex("+1", 1, 5)));
        check("index empty rejected", () -> assertThrows(ScriptException.class, null,
                () -> ScriptParser.parseIndex("", 1, 5)));
        check("index fullwidth rejected", () -> assertThrows(ScriptException.class, null,
                () -> ScriptParser.parseIndex("１", 1, 5)));
        check("index error carries position", () -> {
            try {
                ScriptParser.parseIndex("x", 7, 9);
            } catch (ScriptException e) {
                assertEquals(7, e.line());
                assertEquals(9, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
    }

    private static void parseLineChecks() {
        check("blank line is null", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   \t  ", 1));
        });
        check("comment line is null", () -> {
            assertEquals(null, ScriptParser.parseLine("# push_back a", 1));
            assertEquals(null, ScriptParser.parseLine("   \t# comment", 1));
        });
        check("push_back parses value", () -> {
            Op op = ScriptParser.parseLine("push_back hello", 3);
            assertEquals("push_back", op.kind());
            assertEquals("hello", op.value());
            assertEquals(3, op.line());
            assertEquals(1, op.column());
        });
        check("push_front parses korean value", () -> {
            Op op = ScriptParser.parseLine("push_front 안녕", 1);
            assertEquals("push_front", op.kind());
            assertEquals("안녕", op.value());
        });
        check("value may contain hash", () -> assertEquals("#tag",
                ScriptParser.parseLine("push_back #tag", 1).value()));
        check("value may contain comma", () -> assertEquals("a,b",
                ScriptParser.parseLine("push_back a,b", 1).value()));
        check("indented command column", () -> assertEquals(4,
                ScriptParser.parseLine("\t  push_back a", 1).column()));
        check("trailing blanks ignored", () -> assertEquals("a",
                ScriptParser.parseLine("push_back a   \t", 1).value()));
        check("all zero-argument commands", () -> {
            String[] commands = {"pop_front", "pop_back", "peek_front", "peek_back",
                "size", "empty", "clear", "dump"};
            for (String command : commands) {
                Op op = ScriptParser.parseLine(command, 1);
                assertEquals(command, op.kind());
                assertEquals(1, op.column());
            }
        });
        check("get parses index", () -> {
            Op op = ScriptParser.parseLine("get 12", 1);
            assertEquals("get", op.kind());
            assertEquals(12, op.index());
            assertEquals(null, op.value());
        });
        check("unknown command message and position", () -> {
            try {
                ScriptParser.parseLine("  push a", 4);
            } catch (ScriptException e) {
                assertEquals("unknown command 'push'.", e.getMessage());
                assertEquals(4, e.line());
                assertEquals(3, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("unknown command with arguments", () -> assertThrows(ScriptException.class,
                "unknown command 'swap'.", () -> ScriptParser.parseLine("swap a b", 1)));
        check("missing push value", () -> {
            try {
                ScriptParser.parseLine("push_back", 2);
            } catch (ScriptException e) {
                assertEquals("push_back requires an argument.", e.getMessage());
                assertEquals(10, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("missing value column after indent", () -> {
            try {
                ScriptParser.parseLine("  push_front   ", 1);
            } catch (ScriptException e) {
                assertEquals("push_front requires an argument.", e.getMessage());
                assertEquals(13, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("missing get argument", () -> {
            try {
                ScriptParser.parseLine("get", 1);
            } catch (ScriptException e) {
                assertEquals("get requires an argument.", e.getMessage());
                assertEquals(4, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("extra argument to push", () -> {
            try {
                ScriptParser.parseLine("push_back a b", 1);
            } catch (ScriptException e) {
                assertEquals("unexpected argument 'b'.", e.getMessage());
                assertEquals(13, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("extra argument to zero-argument command", () -> {
            try {
                ScriptParser.parseLine("size  foo", 1);
            } catch (ScriptException e) {
                assertEquals("unexpected argument 'foo'.", e.getMessage());
                assertEquals(7, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("extra argument column counts code points", () -> {
            try {
                ScriptParser.parseLine("push_back 가나다 다라", 1);
            } catch (ScriptException e) {
                assertEquals("unexpected argument '다라'.", e.getMessage());
                assertEquals(15, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("unknown korean command column counts code points", () -> {
            try {
                ScriptParser.parseLine("  한글명령", 1);
            } catch (ScriptException e) {
                assertEquals("unknown command '한글명령'.", e.getMessage());
                assertEquals(3, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("get invalid index column", () -> {
            try {
                ScriptParser.parseLine("  get x", 1);
            } catch (ScriptException e) {
                assertEquals("invalid index 'x': expected a non-negative integer.",
                        e.getMessage());
                assertEquals(7, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("get extra argument before index check", () -> assertThrows(
                ScriptException.class, "unexpected argument 'y'.",
                () -> ScriptParser.parseLine("get x y", 1)));
        check("emoji before column counts as one code point", () -> {
            try {
                ScriptParser.parseLine("push_back 👋 extra", 1);
            } catch (ScriptException e) {
                assertEquals("unexpected argument 'extra'.", e.getMessage());
                assertEquals(13, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
    }

    private static void parseScriptChecks() {
        check("empty script has no ops", () -> assertEquals(List.of(),
                ScriptParser.parse(List.of())));
        check("blank and comment lines skipped", () -> assertEquals(List.of("dump"),
                kinds(ScriptParser.parse(List.of("# header", "", "  ", "dump", "  # note")))));
        check("line numbers count blank and comment lines", () -> {
            List<Op> ops = ScriptParser.parse(List.of("# c", "", "dump", "size"));
            assertEquals(3, ops.get(0).line());
            assertEquals(4, ops.get(1).line());
        });
        check("first parse error wins", () -> {
            try {
                ScriptParser.parse(List.of("dump", "bogus", "also bad"));
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals("unknown command 'bogus'.", e.getMessage());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("sample script parses", () -> {
            List<String> lines = Files.readAllLines(Path.of("samples", "sample.dq"),
                    StandardCharsets.UTF_8);
            List<Op> ops = ScriptParser.parse(lines);
            assertEquals(14, ops.size());
            assertEquals("push_back", ops.get(0).kind());
            assertEquals("안녕", ops.get(2).value());
            assertEquals("dump", ops.get(13).kind());
        });
    }

    private static List<String> kinds(List<Op> ops) {
        List<String> result = new ArrayList<>();
        for (Op op : ops) {
            result.add(op.kind());
        }
        return result;
    }

    // -- backends -----------------------------------------------------------

    private static void arrayBackendChecks() throws Exception {
        check("array backend name", () -> assertEquals("array",
                new CircularArrayBackend(null).backendName()));
        check("array initial capacity", () -> assertEquals(8,
                new CircularArrayBackend(null).capacity()));
        check("array capacity bounded by limit", () -> {
            assertEquals(3, new CircularArrayBackend(3).capacity());
            assertEquals(8, new CircularArrayBackend(20).capacity());
        });
        check("array nodes is null", () -> assertEquals(null,
                new CircularArrayBackend(null).nodes()));
        check("array new deque is empty", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            assertEquals(0, d.size());
            assertTrue(d.isEmpty(), "new deque should be empty");
            assertEquals(List.of(), d.values());
        });
        check("array push back and peek", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            d.pushBack("a");
            d.pushBack("b");
            assertEquals(2, d.size());
            assertEquals("b", d.peekBack());
            assertEquals("a", d.peekFront());
            assertEquals(List.of("a", "b"), d.values());
        });
        check("array push front puts value first", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            d.pushBack("b");
            d.pushFront("a");
            assertEquals(List.of("a", "b"), d.values());
        });
        check("array pop front order", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            d.pushBack("a");
            d.pushBack("b");
            d.pushFront("z");
            assertEquals("z", d.popFront());
            assertEquals("a", d.popFront());
            assertEquals(1, d.size());
        });
        check("array pop back order", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            d.pushBack("a");
            d.pushBack("b");
            d.pushFront("z");
            assertEquals("b", d.popBack());
            assertEquals("a", d.popBack());
            assertEquals("z", d.popBack());
            assertTrue(d.isEmpty(), "deque should be empty");
        });
        check("array interleaved ends", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            for (String value : new String[] {"1", "2", "3"}) {
                d.pushBack(value);
            }
            d.pushFront("0");
            d.pushBack("4");
            assertEquals(List.of("0", "1", "2", "3", "4"), d.values());
            assertEquals("4", d.popBack());
            assertEquals("0", d.popFront());
            assertEquals(List.of("1", "2", "3"), d.values());
        });
        check("array get every position", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            for (String value : new String[] {"a", "b", "c", "d"}) {
                d.pushBack(value);
            }
            assertEquals("a", d.get(0));
            assertEquals("b", d.get(1));
            assertEquals("c", d.get(2));
            assertEquals("d", d.get(3));
        });
        check("array get after rotation", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            for (String value : new String[] {"a", "b", "c", "d", "e"}) {
                d.pushBack(value);
            }
            d.popFront();
            d.popFront();
            d.pushBack("f");
            assertEquals(List.of("c", "d", "e", "f"), d.values());
            assertEquals("c", d.get(0));
            assertEquals("e", d.get(2));
            assertEquals("f", d.get(3));
        });
        check("array get out of range", () -> assertThrows(DequeException.class,
                "index 1 is out of range for size 1.", () -> {
                    DequeBackend d = new CircularArrayBackend(null);
                    d.pushBack("a");
                    d.get(1);
                }));
        check("array get empty", () -> assertThrows(DequeException.class,
                "index 0 is out of range for size 0.",
                () -> new CircularArrayBackend(null).get(0)));
        check("array underflow messages", () -> {
            assertThrows(DequeException.class, "pop_front on an empty deque.",
                    () -> new CircularArrayBackend(null).popFront());
            assertThrows(DequeException.class, "pop_back on an empty deque.",
                    () -> new CircularArrayBackend(null).popBack());
            assertThrows(DequeException.class, "peek_front on an empty deque.",
                    () -> new CircularArrayBackend(null).peekFront());
            assertThrows(DequeException.class, "peek_back on an empty deque.",
                    () -> new CircularArrayBackend(null).peekBack());
        });
        check("array clear allows reuse and keeps capacity", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            for (int i = 0; i < 9; i++) {
                d.pushBack("v" + i);
            }
            d.clear();
            assertEquals(0, d.size());
            assertEquals(16, d.capacity());
            d.pushFront("x");
            assertEquals(List.of("x"), d.values());
        });
        check("array capacity limit messages", () -> {
            DequeBackend d = new CircularArrayBackend(2);
            d.pushBack("a");
            d.pushBack("b");
            assertThrows(DequeException.class, "push_back exceeds the capacity of 2.",
                    () -> d.pushBack("c"));
            DequeBackend one = new CircularArrayBackend(1);
            one.pushFront("a");
            assertThrows(DequeException.class, "push_front exceeds the capacity of 1.",
                    () -> one.pushFront("b"));
        });
        check("array pop frees capacity", () -> {
            DequeBackend d = new CircularArrayBackend(2);
            d.pushBack("a");
            d.pushBack("b");
            d.popFront();
            d.pushBack("c");
            assertEquals(List.of("b", "c"), d.values());
        });
        check("array grows by doubling", () -> {
            CircularArrayBackend d = new CircularArrayBackend(null);
            for (int i = 0; i < 8; i++) {
                d.pushBack(Integer.toString(i));
            }
            assertEquals(0, d.reallocations());
            d.pushBack("8");
            assertEquals(16, d.capacity());
            assertEquals(1, d.reallocations());
            assertEquals(9, d.size());
        });
        check("array growth preserves order after rotation", () -> {
            CircularArrayBackend d = new CircularArrayBackend(null);
            d.pushBack("a");
            d.pushBack("b");
            d.pushFront("z");
            d.popFront();
            for (int i = 0; i < 10; i++) {
                d.pushBack("n" + i);
            }
            List<String> expected = new ArrayList<>(List.of("a", "b"));
            for (int i = 0; i < 10; i++) {
                expected.add("n" + i);
            }
            assertEquals(expected, d.values());
        });
        check("array growth clamped to limit", () -> {
            CircularArrayBackend d = new CircularArrayBackend(10);
            for (int i = 0; i < 8; i++) {
                d.pushBack(Integer.toString(i));
            }
            assertEquals(8, d.capacity());
            d.pushBack("8");
            assertEquals(10, d.capacity());
            assertEquals(1, d.reallocations());
            d.pushBack("9");
            assertThrows(DequeException.class, "push_back exceeds the capacity of 10.",
                    () -> d.pushBack("10"));
            assertEquals(1, d.reallocations());
        });
        check("array ring wraps without growth", () -> {
            CircularArrayBackend d = new CircularArrayBackend(null);
            for (int i = 0; i < 20; i++) {
                d.pushFront("x");
                d.popBack();
            }
            assertEquals(0, d.reallocations());
            assertEquals(8, d.capacity());
            assertEquals(0, d.size());
        });
        check("array push front wraps index", () -> {
            CircularArrayBackend d = new CircularArrayBackend(null);
            for (int i = 0; i < 8; i++) {
                d.pushBack(Integer.toString(i));
            }
            d.popFront();
            d.pushFront("new");
            List<String> expected = new ArrayList<>(List.of("new"));
            for (int i = 1; i < 8; i++) {
                expected.add(Integer.toString(i));
            }
            assertEquals(expected, d.values());
        });
        check("array korean and emoji", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            d.pushBack("안녕");
            d.pushFront("👋");
            assertEquals(List.of("👋", "안녕"), d.values());
            assertEquals("안녕", d.popBack());
        });
        check("array many push pop cycles", () -> {
            DequeBackend d = new CircularArrayBackend(null);
            for (int round = 0; round < 40; round++) {
                d.pushBack("b" + round);
                d.pushFront("f" + round);
                d.popFront();
                d.popBack();
            }
            assertTrue(d.isEmpty(), "deque should end empty");
        });
        check("array limit exposed", () -> {
            assertEquals(null, new CircularArrayBackend(null).limit());
            assertEquals(3, new CircularArrayBackend(3).limit());
        });
    }

    private static void linkedBackendChecks() throws Exception {
        check("linked backend name", () -> assertEquals("list",
                new LinkedBackend(null).backendName()));
        check("linked capacity is null", () -> assertEquals(null,
                new LinkedBackend(null).capacity()));
        check("linked nodes follow size", () -> {
            DequeBackend d = new LinkedBackend(null);
            assertEquals(0, d.nodes());
            d.pushBack("a");
            d.pushFront("b");
            assertEquals(2, d.nodes());
            d.popFront();
            assertEquals(1, d.nodes());
            d.clear();
            assertEquals(0, d.nodes());
        });
        check("linked new deque is empty", () -> {
            DequeBackend d = new LinkedBackend(null);
            assertEquals(0, d.size());
            assertTrue(d.isEmpty(), "new deque should be empty");
            assertEquals(List.of(), d.values());
        });
        check("linked push and peek", () -> {
            DequeBackend d = new LinkedBackend(null);
            d.pushBack("a");
            d.pushBack("b");
            assertEquals(2, d.size());
            assertEquals("b", d.peekBack());
            assertEquals("a", d.peekFront());
            assertEquals(List.of("a", "b"), d.values());
        });
        check("linked push front", () -> {
            DequeBackend d = new LinkedBackend(null);
            d.pushBack("b");
            d.pushFront("a");
            assertEquals(List.of("a", "b"), d.values());
        });
        check("linked pops from both ends", () -> {
            DequeBackend d = new LinkedBackend(null);
            d.pushBack("a");
            d.pushBack("b");
            d.pushFront("z");
            assertEquals("z", d.popFront());
            assertEquals("b", d.popBack());
            assertEquals("a", d.popFront());
            assertTrue(d.isEmpty(), "deque should be empty");
        });
        check("linked interleaved after pops", () -> {
            DequeBackend d = new LinkedBackend(null);
            d.pushBack("a");
            d.pushFront("z");
            d.popFront();
            d.popBack();
            assertTrue(d.isEmpty(), "deque should be empty");
            d.pushFront("again");
            assertEquals(List.of("again"), d.values());
            assertEquals("again", d.popBack());
            assertTrue(d.isEmpty(), "deque should be empty");
        });
        check("linked get from both ends", () -> {
            DequeBackend d = new LinkedBackend(null);
            for (int i = 0; i < 10; i++) {
                d.pushBack(Integer.toString(i));
            }
            for (int i = 0; i < 10; i++) {
                assertEquals(Integer.toString(i), d.get(i));
            }
            assertEquals("2", d.get(2));
            assertEquals("8", d.get(8));
        });
        check("linked get after rotation", () -> {
            DequeBackend d = new LinkedBackend(null);
            for (String value : new String[] {"a", "b", "c", "d", "e"}) {
                d.pushBack(value);
            }
            d.popFront();
            d.popFront();
            d.pushBack("f");
            assertEquals(List.of("c", "d", "e", "f"), d.values());
            assertEquals("c", d.get(0));
            assertEquals("e", d.get(2));
            assertEquals("f", d.get(3));
        });
        check("linked get out of range", () -> assertThrows(DequeException.class,
                "index 1 is out of range for size 1.", () -> {
                    DequeBackend d = new LinkedBackend(null);
                    d.pushBack("a");
                    d.get(1);
                }));
        check("linked get empty", () -> assertThrows(DequeException.class,
                "index 0 is out of range for size 0.", () -> new LinkedBackend(null).get(0)));
        check("linked underflow messages", () -> {
            assertThrows(DequeException.class, "pop_front on an empty deque.",
                    () -> new LinkedBackend(null).popFront());
            assertThrows(DequeException.class, "pop_back on an empty deque.",
                    () -> new LinkedBackend(null).popBack());
            assertThrows(DequeException.class, "peek_front on an empty deque.",
                    () -> new LinkedBackend(null).peekFront());
            assertThrows(DequeException.class, "peek_back on an empty deque.",
                    () -> new LinkedBackend(null).peekBack());
        });
        check("linked clear on empty is harmless", () -> {
            DequeBackend d = new LinkedBackend(null);
            d.clear();
            assertEquals(0, d.size());
        });
        check("linked capacity limit messages", () -> {
            DequeBackend d = new LinkedBackend(2);
            d.pushBack("a");
            d.pushBack("b");
            assertThrows(DequeException.class, "push_back exceeds the capacity of 2.",
                    () -> d.pushBack("c"));
            DequeBackend one = new LinkedBackend(1);
            one.pushFront("a");
            assertThrows(DequeException.class, "push_front exceeds the capacity of 1.",
                    () -> one.pushFront("b"));
        });
        check("linked pop frees capacity", () -> {
            DequeBackend d = new LinkedBackend(2);
            d.pushBack("a");
            d.pushBack("b");
            d.popFront();
            d.pushBack("c");
            assertEquals(List.of("b", "c"), d.values());
        });
        check("linked never reallocates", () -> {
            DequeBackend d = new LinkedBackend(null);
            for (int i = 0; i < 100; i++) {
                d.pushBack(Integer.toString(i));
            }
            assertEquals(0, d.reallocations());
            assertEquals(100, d.size());
        });
        check("linked korean and emoji", () -> {
            DequeBackend d = new LinkedBackend(null);
            d.pushBack("안녕");
            d.pushFront("👋");
            assertEquals(List.of("👋", "안녕"), d.values());
            assertEquals("안녕", d.popBack());
        });
        check("linked many push pop cycles", () -> {
            DequeBackend d = new LinkedBackend(null);
            for (int round = 0; round < 40; round++) {
                d.pushBack("b" + round);
                d.pushFront("f" + round);
                d.popFront();
                d.popBack();
            }
            assertTrue(d.isEmpty(), "deque should end empty");
        });
        check("linked limit exposed", () -> {
            assertEquals(null, new LinkedBackend(null).limit());
            assertEquals(3, new LinkedBackend(3).limit());
        });
        check("makeBackend returns requested backend", () -> {
            assertTrue(Engine.makeBackend("array", null) instanceof CircularArrayBackend,
                    "array backend expected");
            assertTrue(Engine.makeBackend("list", null) instanceof LinkedBackend,
                    "list backend expected");
        });
        check("makeBackend rejects unknown", () -> assertThrows(
                IllegalArgumentException.class, "unknown backend 'stack'",
                () -> Engine.makeBackend("stack", null)));
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() throws Exception {
        check("pushes print nothing", () -> assertEquals("",
                run("push_back a", "push_front b").output()));
        check("pop_front prints value", () -> assertEquals("a\n",
                run("push_back a", "push_back b", "pop_front").output()));
        check("pop_back prints value", () -> assertEquals("b\n",
                run("push_back a", "push_back b", "pop_back").output()));
        check("peeks print without removing", () -> assertEquals("a\nb\n2\n",
                run("push_back a", "push_back b", "peek_front", "peek_back", "size").output()));
        check("get prints value", () -> assertEquals("b\n",
                run("push_back a", "push_back b", "push_back c", "get 1").output()));
        check("size and empty", () -> assertEquals("true\nfalse\n1\n",
                run("empty", "push_back a", "empty", "size").output()));
        check("dump format", () -> assertEquals("[]\n[a, b]\n",
                run("dump", "push_back a", "push_back b", "dump").output()));
        check("clear empties", () -> assertEquals("0\ntrue\n",
                run("push_back a", "clear", "size", "empty").output()));
        check("backends give identical output", () -> {
            String[] lines = {"push_back a", "push_back b", "push_front z", "get 1",
                "dump", "pop_front", "pop_back", "peek_front", "size", "empty", "clear",
                "empty"};
            assertEquals(runOn("array", null, lines).output(),
                    runOn("list", null, lines).output());
        });
        check("counts operations pushes pops", () -> {
            RunResult r = run("push_back a", "push_front b", "pop_front", "peek_back",
                    "size", "empty", "get 0", "dump");
            assertEquals(8, r.operations());
            assertEquals(2, r.pushes());
            assertEquals(1, r.pops());
            assertEquals(1, r.size());
            assertEquals(List.of("a"), r.contents());
        });
        check("peak size tracks maximum", () -> {
            RunResult r = run("push_back a", "push_back b", "push_back c", "pop_front",
                    "pop_front", "push_back d");
            assertEquals(3, r.peakSize());
            assertEquals(2, r.size());
        });
        check("peak size zero for empty script", () -> {
            RunResult r = run();
            assertEquals(0, r.peakSize());
            assertEquals(0, r.operations());
            assertEquals("", r.output());
        });
        check("array capacity and reallocations in stats", () -> {
            List<String> lines = new ArrayList<>();
            for (int i = 0; i < 9; i++) {
                lines.add("push_back v" + i);
            }
            RunResult r = runOn("array", null, lines.toArray(new String[0]));
            assertEquals(16, r.capacity());
            assertEquals(1, r.reallocations());
            assertEquals(null, r.nodes());
            assertEquals("array", r.backend());
        });
        check("array no reallocation within initial capacity", () -> {
            List<String> lines = new ArrayList<>();
            for (int i = 0; i < 8; i++) {
                lines.add("push_back v" + i);
            }
            RunResult r = runOn("array", null, lines.toArray(new String[0]));
            assertEquals(8, r.capacity());
            assertEquals(0, r.reallocations());
        });
        check("list nodes follow final size", () -> {
            RunResult r = runOn("list", null, "push_back a", "push_front b", "pop_front",
                    "push_back c");
            assertEquals("list", r.backend());
            assertEquals(null, r.capacity());
            assertEquals(0, r.reallocations());
            assertEquals(2, r.nodes());
        });
        check("limit recorded", () -> {
            RunResult r = runOn("array", 5, "push_back a");
            assertEquals(5, r.limit());
            assertEquals(5, r.capacity());
        });
        check("contents is final state", () -> {
            RunResult r = run("push_back a", "push_front z", "pop_back");
            assertEquals(List.of("z"), r.contents());
            assertEquals(1, r.size());
        });
        check("runtime pop_front empty position", () -> {
            try {
                run("# c", "  pop_front");
            } catch (ScriptException e) {
                assertEquals("pop_front on an empty deque.", e.getMessage());
                assertEquals(2, e.line());
                assertEquals(3, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("runtime pop_back empty", () -> assertThrows(ScriptException.class,
                "pop_back on an empty deque.", () -> run("pop_back")));
        check("runtime peek_front empty", () -> assertThrows(ScriptException.class,
                "peek_front on an empty deque.", () -> run("peek_front")));
        check("runtime peek_back empty", () -> assertThrows(ScriptException.class,
                "peek_back on an empty deque.", () -> run("peek_back")));
        check("runtime get out of range", () -> assertThrows(ScriptException.class,
                "index 2 is out of range for size 2.",
                () -> run("push_back a", "push_back b", "get 2")));
        check("runtime capacity exceeded array", () -> assertThrows(ScriptException.class,
                "push_back exceeds the capacity of 2.",
                () -> runOn("array", 2, "push_back a", "push_back b", "push_back c")));
        check("runtime capacity exceeded list", () -> assertThrows(ScriptException.class,
                "push_front exceeds the capacity of 1.",
                () -> runOn("list", 1, "push_front a", "push_front b")));
        check("runtime error position after clear", () -> {
            try {
                run("push_back a", "clear", "  pop_back");
            } catch (ScriptException e) {
                assertEquals(3, e.line());
                assertEquals(3, e.column());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("parse error wins over earlier runtime error", () -> {
            try {
                Engine.execute(ScriptParser.parse(List.of("pop_front", "bogus")), "array", null);
            } catch (ScriptException e) {
                assertEquals("unknown command 'bogus'.", e.getMessage());
                assertEquals(2, e.line());
                return;
            }
            throw new AssertionError("expected ScriptException");
        });
        check("formatContents", () -> {
            assertEquals("[]", Engine.formatContents(List.of()));
            assertEquals("[a]", Engine.formatContents(List.of("a")));
            assertEquals("[a, 안녕, 👋]", Engine.formatContents(List.of("a", "안녕", "👋")));
        });
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() throws Exception {
        check("jsonQuote plain", () -> assertEquals("\"abc\"", Report.jsonQuote("abc")));
        check("jsonQuote korean", () -> assertEquals("\"안녕\"", Report.jsonQuote("안녕")));
        check("jsonQuote emoji", () -> assertEquals("\"👋\"", Report.jsonQuote("👋")));
        check("jsonQuote quote and backslash",
                () -> assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c")));
        check("jsonQuote controls",
                () -> assertEquals("\"\\b\\f\\n\\r\\t\"", Report.jsonQuote("\b\f\n\r\t")));
        check("jsonQuote other control",
                () -> assertEquals("\"\\u0000\\u0001\\u001f\"",
                        Report.jsonQuote("\u0000\u0001\u001f")));
        check("jsonQuote del not escaped",
                () -> assertEquals("\"\u007f\"", Report.jsonQuote("\u007f")));
        check("array stats exact", () -> assertEquals(
                "backend         array\n"
                        + "capacity        8\n"
                        + "limit           none\n"
                        + "size            2\n"
                        + "peakSize        2\n"
                        + "operations      3\n"
                        + "pushes          2\n"
                        + "pops            0\n"
                        + "reallocations   0\n"
                        + "nodes           -\n"
                        + "contents        [b, a]\n",
                Report.renderStats(runOn("array", null, "push_back a", "push_front b", "size"))));
        check("list stats exact", () -> assertEquals(
                "backend         list\n"
                        + "capacity        -\n"
                        + "limit           none\n"
                        + "size            2\n"
                        + "peakSize        2\n"
                        + "operations      3\n"
                        + "pushes          2\n"
                        + "pops            0\n"
                        + "reallocations   0\n"
                        + "nodes           2\n"
                        + "contents        [b, a]\n",
                Report.renderStats(runOn("list", null, "push_back a", "push_front b", "size"))));
        check("stats with limit and reallocations", () -> {
            List<String> lines = new ArrayList<>();
            for (int i = 0; i < 9; i++) {
                lines.add("push_back v" + i);
            }
            String text = Report.renderStats(runOn("array", 10, lines.toArray(new String[0])));
            assertTrue(text.contains("capacity        10\n"), "capacity 10");
            assertTrue(text.contains("limit           10\n"), "limit 10");
            assertTrue(text.contains("reallocations   1\n"), "one reallocation");
        });
        check("stats empty contents", () -> assertTrue(
                Report.renderStats(run()).contains("contents        []\n"),
                "empty contents row"));
        check("stats korean contents", () -> assertTrue(
                Report.renderStats(run("push_back 안녕", "push_front 👋"))
                        .contains("contents        [👋, 안녕]\n"),
                "korean contents row"));
        check("stats keys padded to fourteen", () -> {
            String text = Report.renderStats(run());
            for (String row : text.split("\n")) {
                if (row.isEmpty()) {
                    continue;
                }
                assertEquals("  ", row.substring(14, 16));
                assertTrue(row.charAt(0) != ' ', "row starts with key");
            }
        });
        check("array json exact", () -> assertEquals(
                "{\n"
                        + "  \"backend\": \"array\",\n"
                        + "  \"capacity\": 8,\n"
                        + "  \"limit\": null,\n"
                        + "  \"size\": 2,\n"
                        + "  \"peakSize\": 2,\n"
                        + "  \"operations\": 2,\n"
                        + "  \"pushes\": 2,\n"
                        + "  \"pops\": 0,\n"
                        + "  \"reallocations\": 0,\n"
                        + "  \"nodes\": null,\n"
                        + "  \"contents\": [\n"
                        + "    \"b\",\n"
                        + "    \"a\"\n"
                        + "  ]\n"
                        + "}\n",
                Report.renderJson(runOn("array", null, "push_back a", "push_front b"))));
        check("list json exact", () -> assertEquals(
                "{\n"
                        + "  \"backend\": \"list\",\n"
                        + "  \"capacity\": null,\n"
                        + "  \"limit\": 3,\n"
                        + "  \"size\": 1,\n"
                        + "  \"peakSize\": 1,\n"
                        + "  \"operations\": 1,\n"
                        + "  \"pushes\": 1,\n"
                        + "  \"pops\": 0,\n"
                        + "  \"reallocations\": 0,\n"
                        + "  \"nodes\": 1,\n"
                        + "  \"contents\": [\n"
                        + "    \"a\"\n"
                        + "  ]\n"
                        + "}\n",
                Report.renderJson(runOn("list", 3, "push_back a"))));
        check("json empty contents inline", () -> assertTrue(
                Report.renderJson(run()).contains("  \"contents\": []\n"), "inline []"));
        check("json escapes special characters", () -> {
            String text = Report.renderJson(run("push_back a\"b", "push_back c\\d",
                    "push_back e\u0001f"));
            assertTrue(text.contains("    \"a\\\"b\",\n"), "quote escape");
            assertTrue(text.contains("    \"c\\\\d\",\n"), "backslash escape");
            assertTrue(text.contains("    \"e\\u0001f\"\n"), "control escape");
        });
        check("json escapes nul in value", () -> {
            String text = Report.renderJson(run("push_back a\u0000b"));
            assertTrue(text.contains("    \"a\\u0000b\"\n"), "nul escape");
        });
        check("reports end with newline", () -> {
            RunResult r = run("dump");
            assertTrue(Report.renderStats(r).endsWith("\n"), "stats newline");
            assertTrue(Report.renderJson(r).endsWith("\n"), "json newline");
        });
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("help long", () -> {
            CliResult r = cli(new String[] {"--help"}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals(Cli.USAGE, r.out());
            assertEquals("", r.err());
        });
        check("help short", () -> {
            CliResult r = cli(new String[] {"-h"}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals(Cli.USAGE, r.out());
        });
        check("help wins over invalid backend", () -> {
            CliResult r = cli(new String[] {"--help", "--backend", "nope"}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals(Cli.USAGE, r.out());
        });
        check("usage text lists options", () -> {
            assertTrue(Cli.USAGE.contains("Usage: dequeops [options] [FILE]"), "usage line");
            assertTrue(Cli.USAGE.contains("-b, --backend NAME"), "backend option");
            assertTrue(Cli.USAGE.contains("-c, --capacity N"), "capacity option");
            assertTrue(Cli.USAGE.contains("--stats"), "stats option");
            assertTrue(Cli.USAGE.contains("--json"), "json option");
            assertTrue(Cli.USAGE.contains(
                    "Exit status: 0 success, 2 usage or script error,"), "exit line");
        });
        check("unknown option", () -> {
            CliResult r = cli(new String[] {"--nope"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("", r.out());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'dequeops --help' for more information.\n", r.err());
        });
        check("too many files", () -> {
            CliResult r = cli(new String[] {"a.dq", "b.dq"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("Error: expected at most one input file, got 2.\n"
                    + "Try 'dequeops --help' for more information.\n", r.err());
        });
        check("invalid backend", () -> {
            CliResult r = cli(new String[] {"--backend", "stack", "-"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("Error: invalid backend 'stack': expected 'array' or 'list'.\n"
                    + "Try 'dequeops --help' for more information.\n", r.err());
        });
        check("backend missing value", () -> {
            CliResult r = cli(new String[] {"--backend"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("Error: option '--backend' requires a value.\n"
                    + "Try 'dequeops --help' for more information.\n", r.err());
        });
        check("backend short missing value", () -> {
            CliResult r = cli(new String[] {"-b"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertTrue(r.err().startsWith("Error: option '-b' requires a value.\n"),
                    "short backend message");
        });
        check("capacity zero", () -> {
            CliResult r = cli(new String[] {"--capacity", "0", "-"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("Error: invalid capacity '0': expected a positive integer.\n"
                    + "Try 'dequeops --help' for more information.\n", r.err());
        });
        check("capacity negative", () -> {
            CliResult r = cli(new String[] {"--capacity=-3", "-"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertTrue(r.err().startsWith(
                    "Error: invalid capacity '-3': expected a positive integer.\n"), "msg");
        });
        check("capacity letters", () -> {
            CliResult r = cli(new String[] {"-c", "abc", "-"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertTrue(r.err().startsWith(
                    "Error: invalid capacity 'abc': expected a positive integer.\n"), "msg");
        });
        check("capacity too large", () -> {
            CliResult r = cli(new String[] {"--capacity", "1000001", "-"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertTrue(r.err().startsWith(
                    "Error: invalid capacity '1000001': expected a positive integer.\n"), "msg");
        });
        check("capacity missing value", () -> {
            CliResult r = cli(new String[] {"-c"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertTrue(r.err().startsWith("Error: option '-c' requires a value.\n"), "msg");
        });
        check("stats and json together", () -> {
            CliResult r = cli(new String[] {"--stats", "--json", "-"}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertTrue(r.err().startsWith(
                    "Error: options '--json' and '--stats' cannot be used together.\n"),
                    "msg");
        });
        check("double dash ends options", () -> {
            Path file = write("-weird.dq", "size\n");
            CliResult r = cli(new String[] {"--", file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("0\n", r.out());
        });
    }

    private static void cliRunChecks() throws Exception {
        check("file output", () -> {
            Path file = write("ops.dq", "push_back a\npush_back b\npop_front\n");
            CliResult r = cli(new String[] {file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("a\n", r.out());
            assertEquals("", r.err());
        });
        check("stats mode", () -> {
            Path file = write("ops-stats.dq", "push_back a\npush_back b\npop_front\n");
            CliResult r = cli(new String[] {"--stats", file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().contains("backend         array\n"), "array row");
            assertTrue(r.out().contains("operations      3\n"), "operations row");
        });
        check("list backend stats", () -> {
            Path file = write("ops-list.dq", "push_back a\npush_back b\npop_front\n");
            CliResult r = cli(new String[] {"--backend", "list", "--stats",
                file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertTrue(r.out().contains("backend         list\n"), "list row");
            assertTrue(r.out().contains("nodes           1\n"), "nodes row");
        });
        check("json mode", () -> {
            Path file = write("ops-json.dq", "push_back a\npush_back b\npop_front\n");
            CliResult r = cli(new String[] {"--json", file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("", r.err());
            assertTrue(r.out().contains("  \"backend\": \"array\",\n"), "backend json");
            assertTrue(r.out().contains("  \"size\": 1,\n"), "size json");
            assertTrue(r.out().contains("  \"contents\": [\n    \"b\"\n  ]\n"), "contents json");
        });
        check("backend equals form", () -> {
            Path file = write("ops-eq.dq", "push_back a\n");
            CliResult r = cli(new String[] {"--backend=list", "--stats", file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertTrue(r.out().contains("backend         list\n"), "list row");
        });
        check("options after file", () -> {
            Path file = write("ops-after.dq", "push_back a\npop_front\n");
            CliResult r = cli(new String[] {file.toString(), "--backend", "list"}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("a\n", r.out());
        });
        check("stdin by default", () -> {
            CliResult r = cli(new String[] {}, "push_back x\ndump\n");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("[x]\n", r.out());
            assertEquals("", r.err());
        });
        check("stdin with dash", () -> {
            CliResult r = cli(new String[] {"-"}, "size\n");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("0\n", r.out());
        });
        check("empty stdin succeeds with no output", () -> {
            CliResult r = cli(new String[] {}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("", r.out());
            assertEquals("", r.err());
        });
        check("capacity option", () -> {
            CliResult r = cli(new String[] {"--capacity", "2", "--stats"},
                    "push_back a\npush_back b\n");
            assertEquals(Cli.EXIT_OK, r.status());
            assertTrue(r.out().contains("limit           2\n"), "limit row");
            assertTrue(r.out().contains("capacity        2\n"), "capacity row");
        });
        check("capacity exceeded via stdin", () -> {
            CliResult r = cli(new String[] {"-c", "2"},
                    "push_back a\npush_back b\npush_back c\n");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 3, column 1: "
                    + "push_back exceeds the capacity of 2.\n", r.err());
        });
        check("runtime error position and no output", () -> {
            CliResult r = cli(new String[] {}, "dump\n  pop_front\n");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("", r.out());
            assertEquals("Error: <stdin>: line 2, column 3: pop_front on an empty deque.\n",
                    r.err());
        });
        check("syntax error prints file position", () -> {
            Path file = write("bad-syntax.dq", "dump\n\n  push_back\n");
            CliResult r = cli(new String[] {file.toString()}, "");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("", r.out());
            assertEquals("Error: " + file + ": line 3, column 12: "
                    + "push_back requires an argument.\n", r.err());
        });
        check("syntax error wins over earlier runtime error", () -> {
            CliResult r = cli(new String[] {}, "pop_front\nbogus\n");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n",
                    r.err());
        });
        check("crlf and bom file", () -> {
            byte[] bom = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            byte[] body = "push_back a\r\npush_front b\rdump".getBytes(StandardCharsets.UTF_8);
            byte[] data = new byte[bom.length + body.length];
            System.arraycopy(bom, 0, data, 0, bom.length);
            System.arraycopy(body, 0, data, bom.length, body.length);
            Path file = write("crlf.dq", data);
            CliResult r = cli(new String[] {file.toString()}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("[b, a]\n", r.out());
        });
        check("korean column in error", () -> {
            CliResult r = cli(new String[] {}, "push_back 가나다 다라\n");
            assertEquals(Cli.EXIT_ERROR, r.status());
            assertEquals("Error: <stdin>: line 1, column 15: unexpected argument '다라'.\n",
                    r.err());
        });
        check("sample script output", () -> {
            CliResult r = cli(new String[] {"samples/sample.dq"}, "");
            assertEquals(Cli.EXIT_OK, r.status());
            assertEquals("[안녕, a, b]\n안녕\nb\na\n[👋, a]\n2\nfalse\ntrue\n[]\n", r.out());
        });
        check("sample script works on list backend too", () -> {
            CliResult array = cli(new String[] {"samples/sample.dq"}, "");
            CliResult list = cli(new String[] {"--backend", "list", "samples/sample.dq"}, "");
            assertEquals(array.out(), list.out());
            assertEquals(array.status(), list.status());
        });
    }

    private static void cliInputErrorChecks() {
        check("missing file", () -> {
            String missing = tempDir.resolve("missing.dq").toString();
            CliResult r = cli(new String[] {missing}, "");
            assertEquals(Cli.EXIT_INPUT, r.status());
            assertEquals("", r.out());
            assertEquals("Error: cannot read '" + missing + "': No such file or directory\n",
                    r.err());
        });
        check("invalid utf8 file", () -> {
            byte[] data = new byte[] {'d', 'u', 'm', 'p', '\n', (byte) 0xC3, '(', '\n'};
            Path file = write("bad-utf8.dq", data);
            CliResult r = cli(new String[] {file.toString()}, "");
            assertEquals(Cli.EXIT_INPUT, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '" + file + "' is not valid UTF-8 (byte offset 5).\n",
                    r.err());
        });
        check("invalid utf8 stdin", () -> {
            byte[] data = new byte[] {'d', 'u', 'm', 'p', '\n', (byte) 0xFF, '\n'};
            CliResult r = cli(new String[] {}, data);
            assertEquals(Cli.EXIT_INPUT, r.status());
            assertEquals("", r.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 5).\n", r.err());
        });
    }
}
