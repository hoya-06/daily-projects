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
import java.util.PriorityQueue;
import java.util.Random;

/**
 * Day 18 — tests for the Huffman coder (sorted frequency table, hand-written
 * binary min-heap, deterministic tree, iterative codes, encode/decode), the
 * script parser, the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out HuffOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class HuffOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private HuffOpsTest() {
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
        tempDir = Files.createTempDirectory("huffops-test-");
        helperChecks();
        frequencyTableChecks();
        buildChecks();
        encodeDecodeChecks();
        clearChecks();
        propertyChecks();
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

    private static void assertHuffmanError(Check body, String expectedMessage) {
        try {
            body.run();
        } catch (HuffmanException e) {
            if (!expectedMessage.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected HuffmanException but got " + thrown);
        }
        throw new AssertionError("expected HuffmanException to be thrown");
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

    private static Huffman solver(List<long[]> entries) throws HuffmanException {
        Huffman coder = new Huffman();
        for (long[] entry : entries) {
            coder.setFreq((int) entry[0], entry[1]);
        }
        return coder;
    }

    private static Huffman solver(long[]... entries) throws HuffmanException {
        return solver(Arrays.asList(entries));
    }

    private static Huffman fromText(String text) {
        Huffman coder = new Huffman();
        coder.setText(text);
        return coder;
    }

    private static long[] pair(int symbol, long freq) {
        return new long[] {symbol, freq};
    }

    private static List<Op> parse(String script) throws ScriptException {
        return ScriptParser.parse(SourceReader.splitLines(script));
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

    private static CliResult cliScript(String script) {
        return cli(new String[0], script.getBytes(StandardCharsets.UTF_8));
    }

    private static Path write(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path;
    }

    private record CodeEntry(int symbol, long freq, String bits) {
    }

    /** Parses the {@code codes} lines back into (symbol, freq, bits) triples. */
    private static List<CodeEntry> codeEntries(Huffman coder) throws HuffmanException {
        List<CodeEntry> entries = new ArrayList<>();
        for (String line : coder.codesLines()) {
            int open = line.lastIndexOf("(U+");
            int freqAt = line.indexOf(", freq=", open);
            int close = line.indexOf(')', freqAt);
            int colon = line.indexOf("): ", close);
            int symbol = Integer.parseInt(line.substring(open + 3, freqAt), 16);
            long freq = Long.parseLong(line.substring(freqAt + 7, close));
            String bits = line.substring(colon + 3);
            entries.add(new CodeEntry(symbol, freq, bits));
        }
        return entries;
    }

    private static long weightedPathLength(List<CodeEntry> entries) {
        long total = 0;
        for (CodeEntry entry : entries) {
            total += entry.freq() * entry.bits().length();
        }
        return total;
    }

    /** Independent [code]PriorityQueue[/code]-based optimal WPL reference. */
    private static long referenceWpl(long[] freqs) {
        if (freqs.length == 0) {
            return 0;
        }
        if (freqs.length == 1) {
            return freqs[0];
        }
        PriorityQueue<Long> heap = new PriorityQueue<>();
        for (long freq : freqs) {
            heap.add(freq);
        }
        long total = 0;
        while (heap.size() > 1) {
            long merged = heap.poll() + heap.poll();
            total += merged;
            heap.add(merged);
        }
        return total;
    }

    private static void reportResults() {
        for (String failure : failures) {
            System.out.println("FAIL: " + failure);
        }
        if (!failures.isEmpty()) {
            System.out.println(failures.size() + " of " + (passed + failures.size())
                    + " checks failed.");
            System.exit(1);
        }
        System.out.println(passed + " checks passed.");
    }

    // -- helpers ------------------------------------------------------------

    private static void helperChecks() {
        check("format code point ascii", () ->
                assertEquals("U+0061", Huffman.formatCodePoint(0x61)));
        check("format code point hangul", () ->
                assertEquals("U+AC00", Huffman.formatCodePoint(0xAC00)));
        check("format code point emoji", () ->
                assertEquals("U+1F44B", Huffman.formatCodePoint(0x1F44B)));
        check("display char ascii", () -> assertEquals("a", Huffman.displayChar(0x61)));
        check("display char hangul", () -> assertEquals("가", Huffman.displayChar(0xAC00)));
        check("display char emoji", () -> assertEquals("👋", Huffman.displayChar(0x1F44B)));
        check("display char private use", () ->
                assertEquals("\ue000", Huffman.displayChar(0xE000)));
        check("display char NUL escaped", () ->
                assertEquals("\\u0000", Huffman.displayChar(0x00)));
        check("display char LF escaped", () ->
                assertEquals("\\u000A", Huffman.displayChar(0x0A)));
        check("display char DEL escaped", () ->
                assertEquals("\\u007F", Huffman.displayChar(0x7F)));
        check("display char space literal", () ->
                assertEquals(" ", Huffman.displayChar(0x20)));
        check("max frequency", () ->
                assertEquals(9223372036854775807L, Huffman.MAX_FREQUENCY));
    }

    // -- frequency table ----------------------------------------------------

    private static void frequencyTableChecks() {
        check("fresh state", () -> {
            Huffman coder = new Huffman();
            assertEquals(0, coder.symbolCount());
            assertEquals(0, coder.treeNodes());
            assertFalse(coder.built(), "should not be built");
            assertEquals(List.of("symbols: 0", "built: no"), coder.dumpLines());
            assertEquals(null, coder.lastCodeLength());
        });
        check("freq insertion keeps code point order", () -> {
            Huffman coder = solver(pair('r', 2), pair('a', 5), pair(0x1F44B, 1),
                    pair(0xAC00, 3), pair('b', 2));
            assertEquals(5, coder.symbolCount());
            assertEquals(List.of(
                    "symbols: 5",
                    "built: no",
                    "a (U+0061): 5",
                    "b (U+0062): 2",
                    "r (U+0072): 2",
                    "가 (U+AC00): 3",
                    "👋 (U+1F44B): 1"), coder.dumpLines());
        });
        check("freq overwrite", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            coder.setFreq('a', 7);
            assertEquals(List.of("symbols: 2", "built: no", "a (U+0061): 7", "b (U+0062): 2"),
                    coder.dumpLines());
        });
        check("freq zero removes and missing zero is noop", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            coder.setFreq('a', 0);
            coder.setFreq('z', 0);
            assertEquals(List.of("symbols: 1", "built: no", "b (U+0062): 2"), coder.dumpLines());
        });
        check("freq embedded NUL", () -> {
            Huffman coder = solver(pair(0, 4), pair('a', 1));
            assertEquals("\\u0000 (U+0000): 4", coder.dumpLines().get(2));
        });
        check("text counts", () -> {
            Huffman coder = fromText("abracadabra");
            assertEquals(List.of(
                    "symbols: 5",
                    "built: no",
                    "a (U+0061): 5",
                    "b (U+0062): 2",
                    "c (U+0063): 1",
                    "d (U+0064): 1",
                    "r (U+0072): 2"), coder.dumpLines());
            assertTrue(Arrays.equals("abracadabra".codePoints().toArray(), coder.text()),
                    "text code points");
        });
        check("text unicode symbol order", () -> {
            Huffman coder = fromText("가나가👋\ue000가");
            assertEquals(List.of(
                    "symbols: 4",
                    "built: no",
                    "가 (U+AC00): 3",
                    "나 (U+B098): 1",
                    "\ue000 (U+E000): 1",
                    "👋 (U+1F44B): 1"), coder.dumpLines());
        });
        check("text with NUL code point", () -> {
            Huffman coder = fromText("a\u0000a");
            assertEquals(2, coder.symbolCount());
            assertEquals("\\u0000 (U+0000): 1", coder.dumpLines().get(2));
            assertEquals("a (U+0061): 2", coder.dumpLines().get(3));
        });
        check("text empty and clearText", () -> {
            Huffman coder = fromText("abc");
            coder.build();
            assertTrue(coder.built(), "built");
            coder.setText(null);
            assertEquals(0, coder.symbolCount());
            assertFalse(coder.built(), "reset by empty text");
            coder.setText("xyz");
            coder.build();
            coder.clearText();
            assertEquals(0, coder.symbolCount());
            assertEquals(0, coder.text().length);
            assertFalse(coder.built(), "reset by clearText");
        });
        check("text replaces explicit frequencies", () -> {
            Huffman coder = solver(pair('z', 9), pair('a', 2));
            coder.setText("aa");
            assertEquals(List.of("a (U+0061): 2"), coder.dumpLines().subList(2, 3));
            assertEquals(1, coder.symbolCount());
        });
        check("freq updates text-derived table", () -> {
            Huffman coder = fromText("aaab");
            coder.setFreq('b', 5);
            coder.setFreq('c', 3);
            assertEquals(List.of("a (U+0061): 3", "b (U+0062): 5", "c (U+0063): 3"),
                    coder.dumpLines().subList(2, 5));
        });
        check("freq invalidates built tree", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            coder.build();
            assertEquals(3, coder.treeNodes());
            coder.setFreq('a', 3);
            assertFalse(coder.built(), "invalidated");
            assertEquals(0, coder.treeNodes());
        });
        check("text invalidates built tree", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            coder.build();
            coder.setText("abc");
            assertFalse(coder.built(), "invalidated");
            assertEquals(0, coder.treeNodes());
        });
    }

    // -- building -----------------------------------------------------------

    private static void buildChecks() {
        check("build empty table is error", () -> {
            Huffman coder = new Huffman();
            assertHuffmanError(coder::build, "cannot build a Huffman tree with no symbols.");
            assertEquals(0L, coder.builds());
            assertFalse(coder.built(), "not built");
        });
        check("single symbol", () -> {
            Huffman coder = solver(pair('x', 7));
            coder.build();
            assertTrue(coder.built(), "built");
            assertEquals(1, coder.treeNodes());
            assertEquals(List.of("x (U+0078, freq=7): 0"), coder.codesLines());
            assertEquals(List.of("freq=7 x (U+0078)"), coder.treeLines());
            assertEquals(1L, coder.builds());
            assertEquals(1L, coder.heapPushes());
            assertEquals(0L, coder.heapPops());
            assertEquals(0L, coder.comparisons());
            assertEquals(0L, coder.merges());
        });
        check("two symbols equal weights", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertEquals(List.of("a (U+0061, freq=1): 0", "b (U+0062, freq=1): 1"),
                    coder.codesLines());
            assertEquals(List.of("freq=2 internal", "  freq=1 a (U+0061)",
                    "  freq=1 b (U+0062)"), coder.treeLines());
            assertEquals(3L, coder.heapPushes());
            assertEquals(2L, coder.heapPops());
            assertEquals(1L, coder.comparisons());
            assertEquals(1L, coder.merges());
            assertEquals(3, coder.treeNodes());
        });
        check("four equal weights tie-break", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1), pair('c', 1), pair('d', 1));
            coder.build();
            assertEquals(List.of(
                    "a (U+0061, freq=1): 00",
                    "b (U+0062, freq=1): 01",
                    "c (U+0063, freq=1): 10",
                    "d (U+0064, freq=1): 11"), coder.codesLines());
            assertEquals(List.of(
                    "freq=4 internal",
                    "  freq=2 internal",
                    "    freq=1 a (U+0061)",
                    "    freq=1 b (U+0062)",
                    "  freq=2 internal",
                    "    freq=1 c (U+0063)",
                    "    freq=1 d (U+0064)"), coder.treeLines());
            assertEquals(7L, coder.heapPushes());
            assertEquals(6L, coder.heapPops());
            assertEquals(9L, coder.comparisons());
            assertEquals(3L, coder.merges());
            assertEquals(7, coder.treeNodes());
        });
        check("abracadabra codes and tree", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            assertEquals(List.of(
                    "a (U+0061, freq=5): 0",
                    "b (U+0062, freq=2): 110",
                    "c (U+0063, freq=1): 100",
                    "d (U+0064, freq=1): 101",
                    "r (U+0072, freq=2): 111"), coder.codesLines());
            assertEquals(List.of(
                    "freq=11 internal",
                    "  freq=5 a (U+0061)",
                    "  freq=6 internal",
                    "    freq=2 internal",
                    "      freq=1 c (U+0063)",
                    "      freq=1 d (U+0064)",
                    "    freq=4 internal",
                    "      freq=2 b (U+0062)",
                    "      freq=2 r (U+0072)"), coder.treeLines());
            assertEquals(1L, coder.builds());
            assertEquals(9L, coder.heapPushes());
            assertEquals(8L, coder.heapPops());
            assertEquals(17L, coder.comparisons());
            assertEquals(4L, coder.merges());
        });
        check("rebuild counts again and is deterministic", () -> {
            Huffman coder = solver(pair('a', 3), pair('b', 1), pair('c', 2));
            coder.build();
            List<String> firstCodes = coder.codesLines();
            List<String> firstTree = coder.treeLines();
            coder.build();
            assertEquals(firstCodes, coder.codesLines());
            assertEquals(firstTree, coder.treeLines());
            assertEquals(2L, coder.builds());
            assertEquals(4L, coder.merges());
            assertEquals(10L, coder.heapPushes());
            assertEquals(8L, coder.heapPops());
        });
        check("frequency overflow", () -> {
            Huffman coder = solver(pair('a', Huffman.MAX_FREQUENCY), pair('b', 1));
            assertHuffmanError(coder::build, "frequency overflow.");
            assertFalse(coder.built(), "not built");
            assertEquals(0L, coder.builds());
            assertEquals(0L, coder.heapPushes());
            assertEquals(0L, coder.merges());
        });
        check("frequency overflow exact boundary ok", () -> {
            Huffman coder = solver(pair('a', Huffman.MAX_FREQUENCY - 1), pair('b', 1));
            coder.build();
            assertTrue(coder.built(), "built");
            assertEquals("freq=" + Huffman.MAX_FREQUENCY + " internal", coder.treeLines().get(0));
        });
        check("frequency overflow at second merge", () -> {
            Huffman coder = solver(pair('a', Huffman.MAX_FREQUENCY / 2 + 1),
                    pair('b', Huffman.MAX_FREQUENCY / 2 + 1), pair('c', 1));
            assertHuffmanError(coder::build, "frequency overflow.");
            assertFalse(coder.built(), "not built");
        });
        check("queries without tree are errors", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            assertHuffmanError(coder::codesLines, "no Huffman tree has been built.");
            assertHuffmanError(coder::treeLines, "no Huffman tree has been built.");
            assertHuffmanError(() -> coder.encode("a"), "no Huffman tree has been built.");
            assertHuffmanError(() -> coder.decode("0"), "no Huffman tree has been built.");
        });
        check("queries after invalidation are errors", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            coder.build();
            coder.setFreq('a', 4);
            assertHuffmanError(coder::codesLines, "no Huffman tree has been built.");
        });
    }

    // -- encode / decode ----------------------------------------------------

    private static void encodeDecodeChecks() {
        check("encode current text", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            String bits = coder.encode(null);
            assertEquals("01101110100010101101110", bits);
            assertEquals(1L, coder.encodes());
            assertEquals(23L, coder.encodedBits());
            assertEquals(Long.valueOf(23), coder.lastCodeLength());
        });
        check("encode explicit token", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            assertEquals("1000110", coder.encode("cab"));
            assertEquals(7L, coder.encodedBits());
            assertEquals(Long.valueOf(7), coder.lastCodeLength());
        });
        check("encode omitted with unset text is empty", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertEquals("", coder.encode(null));
            assertEquals(1L, coder.encodes());
            assertEquals(0L, coder.encodedBits());
            assertEquals(Long.valueOf(0), coder.lastCodeLength());
        });
        check("encode empty token", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertEquals("", coder.encode(""));
            assertEquals(Long.valueOf(0), coder.lastCodeLength());
        });
        check("encode unknown symbol", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            assertHuffmanError(() -> coder.encode("az"),
                    "symbol z (U+007A) is not in the frequency table.");
            assertEquals(0L, coder.encodes());
            assertEquals(0L, coder.encodedBits());
            assertEquals(null, coder.lastCodeLength());
        });
        check("encode unknown unicode symbol message", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertHuffmanError(() -> coder.encode("👋"),
                    "symbol 👋 (U+1F44B) is not in the frequency table.");
        });
        check("decode round trip", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            String bits = coder.encode(null);
            assertEquals("abracadabra", coder.decode(bits));
            assertEquals(1L, coder.decodes());
            assertEquals(11L, coder.decodedChars());
        });
        check("decode empty", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertEquals("", coder.decode(null));
            assertEquals("", coder.decode(""));
            assertEquals(2L, coder.decodes());
            assertEquals(0L, coder.decodedChars());
        });
        check("decode incomplete", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            assertHuffmanError(() -> coder.decode("11"),
                    "invalid bitstring: incomplete code at end.");
            assertEquals(0L, coder.decodes());
            assertEquals(0L, coder.decodedChars());
        });
        check("decode unexpected character", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            for (String bad : List.of("2", "0x", "0 1", "안", "👋")) {
                try {
                    coder.decode(bad);
                    throw new AssertionError("expected error for " + bad);
                } catch (HuffmanException e) {
                    assertTrue(e.getMessage().startsWith(
                            "invalid bitstring: unexpected character '"), e.getMessage());
                }
            }
            assertEquals(0L, coder.decodes());
        });
        check("decode unexpected control character escape", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertHuffmanError(() -> coder.decode("0\u007F"),
                    "invalid bitstring: unexpected character '\\u007F'.");
        });
        check("decode single symbol tree", () -> {
            Huffman coder = solver(pair('x', 5));
            coder.build();
            assertEquals("xxx", coder.decode("000"));
            assertEquals("", coder.decode(""));
            assertHuffmanError(() -> coder.decode("1"),
                    "invalid bitstring: bit '1' does not match any code.");
            assertHuffmanError(() -> coder.decode("0001"),
                    "invalid bitstring: bit '1' does not match any code.");
            assertHuffmanError(() -> coder.decode("02"),
                    "invalid bitstring: unexpected character '2'.");
        });
        check("decode two symbol tree any complete bitstring", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 1));
            coder.build();
            assertEquals("abab", coder.decode("0101"));
            assertEquals(4L, coder.decodedChars());
        });
        check("encode decode unicode and private use", () -> {
            Huffman coder = fromText("가나가👋\ue000가");
            coder.build();
            String bits = coder.encode(null);
            assertEquals("가나가👋\ue000가", coder.decode(bits));
        });
        check("encode decode embedded NUL", () -> {
            Huffman coder = fromText("a\u0000b\u0000a");
            coder.build();
            String bits = coder.encode(null);
            assertEquals("a\u0000b\u0000a", coder.decode(bits));
            assertEquals(5L, coder.decodedChars());
        });
        check("failed decode leaves counters", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            assertHuffmanError(() -> coder.decode("2"),
                    "invalid bitstring: unexpected character '2'.");
            assertEquals(0L, coder.decodes());
            assertEquals(0L, coder.decodedChars());
        });
    }

    // -- clear --------------------------------------------------------------

    private static void clearChecks() {
        check("clear resets current state keeps counters", () -> {
            Huffman coder = fromText("abracadabra");
            coder.build();
            coder.encode(null);
            coder.decode("0");
            coder.clear();
            assertEquals(0, coder.text().length);
            assertEquals(0, coder.symbolCount());
            assertEquals(0, coder.treeNodes());
            assertFalse(coder.built(), "cleared");
            assertEquals(null, coder.lastCodeLength());
            assertEquals(List.of("symbols: 0", "built: no"), coder.dumpLines());
            assertEquals(1L, coder.builds());
            assertEquals(1L, coder.encodes());
            assertEquals(1L, coder.decodes());
            assertEquals(23L, coder.encodedBits());
            assertEquals(1L, coder.decodedChars());
            assertEquals(9L, coder.heapPushes());
            assertEquals(4L, coder.merges());
        });
        check("clear then reuse", () -> {
            Huffman coder = fromText("ab");
            coder.build();
            coder.clear();
            coder.setText("xy");
            coder.build();
            assertEquals(2L, coder.builds());
            assertEquals(List.of("x (U+0078, freq=1): 0", "y (U+0079, freq=1): 1"),
                    coder.codesLines());
        });
        check("last code length persists across setFreq and rebuild until clear", () -> {
            Huffman coder = solver(pair('a', 1), pair('b', 2));
            coder.build();
            coder.encode("a");
            assertEquals(Long.valueOf(1), coder.lastCodeLength());
            coder.setFreq('a', 3);
            assertEquals(Long.valueOf(1), coder.lastCodeLength());
            coder.build();
            assertEquals(Long.valueOf(1), coder.lastCodeLength());
            coder.clear();
            assertEquals(null, coder.lastCodeLength());
        });
    }

    // -- properties ---------------------------------------------------------

    private static void assertPrefixFree(List<CodeEntry> entries) {
        for (int i = 0; i < entries.size(); i++) {
            for (int j = 0; j < entries.size(); j++) {
                if (i != j) {
                    String left = entries.get(i).bits();
                    String right = entries.get(j).bits();
                    assertFalse(right.startsWith(left),
                            "code " + left + " is a prefix of " + right);
                }
            }
        }
    }

    private static void propertyChecks() {
        check("prefix-free and optimal on known distributions", () -> {
            long[][][] distributions = {
                {{'a', 1}, {'b', 1}},
                {{'a', 1}, {'b', 1}, {'c', 1}},
                {{'a', 5}, {'b', 2}, {'c', 1}, {'d', 1}, {'r', 2}},
                {{'a', 1}, {'b', 2}, {'c', 3}, {'d', 4}, {'e', 5}},
                {{'a', 10}, {'b', 1}, {'c', 1}, {'d', 1}, {'e', 1}, {'f', 1}},
                {{'a', 1}, {'b', 1}, {'c', 2}, {'d', 3}, {'e', 5}, {'f', 8}, {'g', 13}},
            };
            for (long[][] distribution : distributions) {
                Huffman coder = solver(distribution);
                coder.build();
                List<CodeEntry> entries = codeEntries(coder);
                assertPrefixFree(entries);
                long[] freqs = new long[distribution.length];
                for (int i = 0; i < distribution.length; i++) {
                    freqs[i] = distribution[i][1];
                }
                assertEquals(referenceWpl(freqs), weightedPathLength(entries));
            }
        });
        check("codes are sorted by code point", () -> {
            Huffman coder = solver(pair(0x1F44B, 2), pair(0xAC00, 3), pair('a', 1),
                    pair(0xE000, 4));
            coder.build();
            List<CodeEntry> entries = codeEntries(coder);
            assertEquals(List.of((int) 'a', 0xAC00, 0xE000, 0x1F44B),
                    entries.stream().map(CodeEntry::symbol).toList());
        });
        check("random distributions optimal and prefix free", () -> {
            Random random = new Random(20261230L);
            for (int round = 0; round < 60; round++) {
                int size = 1 + random.nextInt(24);
                boolean[] used = new boolean[0x3000];
                long[] freqs = new long[size];
                Huffman coder = new Huffman();
                for (int i = 0; i < size; i++) {
                    int symbol;
                    do {
                        symbol = 0x20 + random.nextInt(0x2FE0);
                    } while (used[symbol]);
                    used[symbol] = true;
                    long freq = 1 + random.nextInt(200);
                    freqs[i] = freq;
                    coder.setFreq(symbol, freq);
                }
                coder.build();
                List<CodeEntry> entries = codeEntries(coder);
                assertPrefixFree(entries);
                assertEquals(size, entries.size());
                assertEquals(referenceWpl(freqs), weightedPathLength(entries));
                if (size > 1) {
                    long numerator = 0;
                    for (CodeEntry entry : entries) {
                        numerator += 1L << (40 - entry.bits().length());
                    }
                    assertEquals(1L << 40, numerator);
                }
            }
        });
        check("random round trips", () -> {
            Random random = new Random(18018L);
            for (int round = 0; round < 50; round++) {
                int size = 1 + random.nextInt(12);
                int[] alphabet = new int[size];
                boolean[] used = new boolean[0x3000];
                StringBuilder text = new StringBuilder();
                Huffman coder = new Huffman();
                for (int i = 0; i < size; i++) {
                    int symbol;
                    do {
                        symbol = 0x20 + random.nextInt(0x2FE0);
                    } while (used[symbol]);
                    used[symbol] = true;
                    alphabet[i] = symbol;
                    coder.setFreq(symbol, 1 + random.nextInt(50));
                }
                int length = 1 + random.nextInt(60);
                for (int i = 0; i < length; i++) {
                    text.appendCodePoint(alphabet[random.nextInt(size)]);
                }
                coder.build();
                String bits = coder.encode(text.toString());
                assertEquals(text.toString(), coder.decode(bits));
                assertEquals((long) bits.length(), coder.encodedBits());
                assertEquals((long) length, coder.decodedChars());
            }
        });
        check("random tokens round trip", () -> {
            Random random = new Random(777L);
            String[] alphabet = {"a", "b", "c", "가", "👋", "\ue000"};
            Huffman coder = new Huffman();
            for (String symbol : alphabet) {
                coder.setFreq(symbol.codePointAt(0), 1 + random.nextInt(9));
            }
            coder.build();
            for (int round = 0; round < 30; round++) {
                StringBuilder token = new StringBuilder();
                int length = 1 + random.nextInt(25);
                for (int i = 0; i < length; i++) {
                    token.append(alphabet[random.nextInt(alphabet.length)]);
                }
                assertEquals(token.toString(), coder.decode(coder.encode(token.toString())));
            }
        });
        check("fibonacci skewed tree has no recursion issue", () -> {
            int count = 70;
            long first = 1;
            long second = 1;
            Huffman coder = new Huffman();
            long[] freqs = new long[count];
            for (int i = 0; i < count; i++) {
                int symbol = 0x1200 + i;
                freqs[i] = first;
                coder.setFreq(symbol, first);
                long next = first + second;
                first = second;
                second = next;
            }
            coder.build();
            List<CodeEntry> entries = codeEntries(coder);
            assertPrefixFree(entries);
            assertEquals(referenceWpl(freqs), weightedPathLength(entries));
            int maxLength = entries.stream().mapToInt(e -> e.bits().length()).max().orElse(0);
            assertEquals(count - 1, maxLength);
            List<String> lines = coder.treeLines();
            assertEquals(2 * count - 1, lines.size());
            long sum = 0;
            for (long freq : freqs) {
                sum += freq;
            }
            assertEquals("freq=" + sum + " internal", lines.get(0));
            int deepest = lines.stream().mapToInt(line -> {
                int i = 0;
                while (i < line.length() && line.charAt(i) == ' ') {
                    i++;
                }
                return i;
            }).max().orElse(0);
            assertEquals(2 * (count - 1), deepest);
        });
        check("skewed powers round trip and all-zero deepest code", () -> {
            Huffman coder = new Huffman();
            StringBuilder text = new StringBuilder();
            for (int i = 0; i < 30; i++) {
                coder.setFreq('a' + i, 1L << i);
                text.append((char) ('a' + i));
            }
            coder.build();
            assertEquals(29, codeEntries(coder).get(0).bits().length());
            assertEquals("0".repeat(29), codeEntries(coder).get(0).bits());
            assertEquals(text.toString(), coder.decode(coder.encode(text.toString())));
        });
        check("heap comparison count on ten equal symbols", () -> {
            Huffman coder = new Huffman();
            for (int i = 0; i < 10; i++) {
                coder.setFreq('A' + i, 1);
            }
            coder.build();
            assertEquals(19L, coder.heapPushes());
            assertEquals(18L, coder.heapPops());
            assertEquals(63L, coder.comparisons());
            assertEquals(9L, coder.merges());
            List<CodeEntry> entries = codeEntries(coder);
            assertPrefixFree(entries);
            assertEquals(34L, weightedPathLength(entries));
            long[] ones = new long[10];
            Arrays.fill(ones, 1L);
            assertEquals(referenceWpl(ones), weightedPathLength(entries));
        });
    }

    // -- source -------------------------------------------------------------

    private static void sourceChecks() {
        check("valid utf8", () -> {
            SourceReader.Source source = new SourceReader.Source("<t>",
                    SourceReader.splitLines(SourceReader.decode("가👋".getBytes(
                            StandardCharsets.UTF_8), "<t>")));
            assertEquals("가👋", String.join("", source.lines()));
        });
        check("one leading BOM dropped", () -> {
            byte[] data = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 't', 'e', 'x', 't'};
            assertEquals("text", SourceReader.decode(data, "<t>"));
            byte[] twice = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 't'};
            assertEquals("\ufefft", SourceReader.decode(twice, "<t>"));
        });
        check("invalid utf8 byte offset", () -> {
            try {
                SourceReader.decode(new byte[] {'a', 'b', 'c', (byte) 0xFF}, "s.huff");
                throw new AssertionError("expected exception");
            } catch (InputException e) {
                assertEquals("'s.huff' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
            try {
                SourceReader.decode(new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80}, "s");
                throw new AssertionError("expected exception");
            } catch (InputException e) {
                assertEquals("'s' is not valid UTF-8 (byte offset 0).", e.getMessage());
            }
        });
        check("line splitting LF CRLF CR", () -> {
            assertEquals(List.of("a", "b", "c", "d"),
                    SourceReader.splitLines("a\nb\r\nc\rd"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\n"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\r\n"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\r"));
            assertEquals(List.of(), SourceReader.splitLines(""));
            assertEquals(List.of(""), SourceReader.splitLines("\n"));
        });
        check("embedded NUL is valid text", () ->
                assertEquals("a\u0000b", SourceReader.decode(new byte[] {'a', 0, 'b'}, "<t>")));
        check("source read stdin", () -> {
            SourceReader.Source source = SourceReader.read("-",
                    new ByteArrayInputStream("text a\n".getBytes(StandardCharsets.UTF_8)));
            assertEquals("<stdin>", source.name());
            assertEquals(List.of("text a"), source.lines());
        });
        check("source read missing file", () -> {
            try {
                SourceReader.read(tempDir.resolve("missing.huff").toString(),
                        new ByteArrayInputStream(new byte[0]));
                throw new AssertionError("expected exception");
            } catch (InputException e) {
                assertTrue(e.getMessage().startsWith("cannot read '"), e.getMessage());
            }
        });
    }

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("blank and comments", () -> {
            for (String line : List.of("", "   ", "\t\t", "# comment", "   # indented", "#")) {
                assertEquals(null, ScriptParser.parseLine(line, 1));
            }
        });
        check("hash marker only whole line", () -> {
            Op op = ScriptParser.parseLine("text #tag", 1);
            assertEquals(List.of("#tag"), op.args());
        });
        check("zero argument commands", () -> {
            for (String command : List.of("clearText", "build", "codes", "tree", "dump",
                    "clear")) {
                Op op = ScriptParser.parseLine(command, 3);
                assertEquals(command, op.kind());
                assertEquals(List.of(), op.args());
                assertEquals(3, op.line());
                assertEquals(1, op.column());
            }
        });
        check("optional argument commands", () -> {
            for (String command : List.of("text", "encode", "decode")) {
                Op without = ScriptParser.parseLine("  " + command, 1);
                assertEquals(command, without.kind());
                assertEquals(List.of(), without.args());
                assertEquals(3, without.column());
                Op with = ScriptParser.parseLine(command + " abc", 1);
                assertEquals(List.of("abc"), with.args());
            }
        });
        check("string tokens verbatim", () -> {
            assertEquals(List.of("\"\""), ScriptParser.parseLine("text \"\"", 1).args());
            assertEquals(List.of("가👋\ue000"), ScriptParser.parseLine("text 가👋\ue000", 1)
                    .args());
            assertEquals(List.of("0101"), ScriptParser.parseLine("decode 0101", 1).args());
        });
        check("tabs and spaces separate tokens", () -> {
            Op op = ScriptParser.parseLine("\ttext\t\tab\t", 1);
            assertEquals(List.of("ab"), op.args());
            assertEquals(2, op.column());
        });
        check("columns count code points", () -> {
            Op op = ScriptParser.parseLine("  freq 가 3", 1);
            assertEquals(3, op.column());
            assertEquals((int) '가', op.symbol());
            assertEquals(3L, op.freq());
        });
        check("freq unicode and NUL symbols", () -> {
            assertEquals(0x1F44B, ScriptParser.parseLine("freq 👋 5", 1).symbol());
            assertEquals(0xE000, ScriptParser.parseLine("freq \ue000 5", 1).symbol());
            assertEquals(0, ScriptParser.parseLine("freq \u0000 5", 1).symbol());
            assertEquals(7L, ScriptParser.parseLine("freq a 0007", 1).freq());
            assertEquals(Huffman.MAX_FREQUENCY,
                    ScriptParser.parseLine("freq a " + Huffman.MAX_FREQUENCY, 1).freq());
        });
        check("freq symbol must be one code point", () -> {
            for (String token : List.of("ab", "\u0000a", "가나")) {
                assertScriptError(() -> ScriptParser.parseLine("freq " + token + " 2", 4), 4, 6,
                        "invalid symbol '" + token + "': expected a single code point.");
            }
        });
        check("freq count validation", () -> {
            assertScriptError(() -> ScriptParser.parseLine("freq a -1", 2), 2, 8,
                    "invalid frequency '-1': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseLine("freq a 1.5", 2), 2, 8,
                    "invalid frequency '1.5': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseLine("freq a 9223372036854775808", 2), 2, 8,
                    "invalid frequency '9223372036854775808': exceeds 9223372036854775807.");
            assertScriptError(() -> ScriptParser.parseLine("freq a x", 2), 2, 8,
                    "invalid frequency 'x': expected a non-negative integer.");
        });
        check("freq count column after unicode symbol", () ->
                assertScriptError(() -> ScriptParser.parseLine("freq 👋 -2", 1), 1, 8,
                        "invalid frequency '-2': expected a non-negative integer."));
        check("unknown command", () ->
                assertScriptError(() -> ScriptParser.parseLine("  bogus a", 5), 5, 3,
                        "unknown command 'bogus'."));
        check("missing arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("freq a", 1), 1, 5,
                    "freq requires 2 arguments.");
            assertScriptError(() -> ScriptParser.parseLine("freq", 1), 1, 5,
                    "freq requires 2 arguments.");
        });
        check("unexpected arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("build now", 1), 1, 7,
                    "unexpected argument 'now'.");
            assertScriptError(() -> ScriptParser.parseLine("text a b", 1), 1, 8,
                    "unexpected argument 'b'.");
            assertScriptError(() -> ScriptParser.parseLine("freq a 1 extra", 1), 1, 10,
                    "unexpected argument 'extra'.");
            assertScriptError(() -> ScriptParser.parseLine("decode 01 10", 1), 1, 11,
                    "unexpected argument '10'.");
        });
        check("parse collects ops and lines", () -> {
            List<Op> ops = parse("# c\ntext ab\n\nbuild\nencode a\ndecode 01\ncodes\ntree\n"
                    + "dump\nclear\n");
            assertEquals(List.of("text", "build", "encode", "decode", "codes", "tree", "dump",
                    "clear"), ops.stream().map(Op::kind).toList());
            assertEquals(List.of(2, 4, 5, 6, 7, 8, 9, 10),
                    ops.stream().map(Op::line).toList());
        });
        check("parse stops at first error", () ->
                assertScriptError(() -> parse("text ab\nbuild\nnope\ncodes\n"), 3, 1,
                        "unknown command 'nope'."));
        check("parse empty script", () -> {
            assertEquals(0, parse("").size());
            assertEquals(0, parse("\n\n# only comments\n").size());
        });
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("empty script", () -> {
            RunResult result = runScript("");
            assertEquals("", result.output());
            assertEquals(0L, result.operations());
            assertEquals(null, result.lastCodeLength());
            assertEquals(0L, result.symbolCount());
            assertEquals(0L, result.treeNodes());
        });
        check("comment and blank only", () ->
                assertEquals(0L, runScript("# hi\n\n   \n\t# there\n").operations()));
        check("full session", () -> {
            RunResult result = runScript(
                    "text abracadabra\n"
                    + "build\n"
                    + "codes\n"
                    + "encode\n"
                    + "decode 01101110100010101101110\n"
                    + "tree\n"
                    + "dump\n"
                    + "clear\n");
            assertEquals(
                    "a (U+0061, freq=5): 0\n"
                    + "b (U+0062, freq=2): 110\n"
                    + "c (U+0063, freq=1): 100\n"
                    + "d (U+0064, freq=1): 101\n"
                    + "r (U+0072, freq=2): 111\n"
                    + "01101110100010101101110\n"
                    + "abracadabra\n"
                    + "freq=11 internal\n"
                    + "  freq=5 a (U+0061)\n"
                    + "  freq=6 internal\n"
                    + "    freq=2 internal\n"
                    + "      freq=1 c (U+0063)\n"
                    + "      freq=1 d (U+0064)\n"
                    + "    freq=4 internal\n"
                    + "      freq=2 b (U+0062)\n"
                    + "      freq=2 r (U+0072)\n"
                    + "symbols: 5\n"
                    + "built: yes\n"
                    + "a (U+0061): 5\n"
                    + "b (U+0062): 2\n"
                    + "c (U+0063): 1\n"
                    + "d (U+0064): 1\n"
                    + "r (U+0072): 2\n", result.output());
            assertEquals(8L, result.operations());
            assertEquals(1L, result.builds());
            assertEquals(1L, result.encodes());
            assertEquals(1L, result.decodes());
            assertEquals(23L, result.encodedBits());
            assertEquals(11L, result.decodedChars());
            assertEquals(null, result.lastCodeLength());
            assertEquals(0L, result.symbolCount());
            assertEquals(0L, result.treeNodes());
        });
        check("clear resets last code length", () -> {
            RunResult result = runScript("text ab\nbuild\nencode\nclear\n");
            assertEquals("01\n", result.output());
            assertEquals(null, result.lastCodeLength());
            assertEquals(1L, result.encodes());
            assertEquals(2L, result.encodedBits());
        });
        check("text and freq together", () -> {
            RunResult result = runScript("freq a 3\nfreq b 1\ntext ab\nfreq b 4\nbuild\n"
                    + "encode\n");
            assertEquals("01\n", result.output());
            assertEquals(2L, result.symbolCount());
            assertEquals(3L, result.treeNodes());
            assertEquals(1L, result.builds());
        });
        check("runtime error carries command position", () ->
                assertScriptError(() -> runScript("text ab\nbuild\n  encode z\n"), 3, 3,
                        "symbol z (U+007A) is not in the frequency table."));
        check("operations count only successful commands", () ->
                assertScriptError(() -> runScript("text ab\nbuild\nencode z\n"), 3, 1,
                        "symbol z (U+007A) is not in the frequency table."));
        check("clear increments operations", () ->
                assertEquals(2L, runScript("clear\nclear\n").operations()));
        check("no tree error positions", () -> {
            assertScriptError(() -> runScript("  codes\n"), 1, 3,
                    "no Huffman tree has been built.");
            assertScriptError(() -> runScript("text a\n tree\n"), 2, 2,
                    "no Huffman tree has been built.");
            assertScriptError(() -> runScript(" text a\n encode a\n"), 2, 2,
                    "no Huffman tree has been built.");
            assertScriptError(() -> runScript("decode 0\n"), 1, 1,
                    "no Huffman tree has been built.");
            assertScriptError(() -> runScript("build\n"), 1, 1,
                    "cannot build a Huffman tree with no symbols.");
        });
        check("decode output has unicode and NUL", () -> {
            RunResult result = runScript("freq 가 1\nfreq \u0000 2\nbuild\ncodes\n"
                    + "encode \u0000가\u0000\n");
            List<String> lines = result.output().lines().toList();
            assertEquals("\\u0000 (U+0000, freq=2): 1", lines.get(0));
            assertEquals("가 (U+AC00, freq=1): 0", lines.get(1));
            assertEquals("101", lines.get(2));
            RunResult decoded = runScript("freq 가 1\nfreq \u0000 2\nbuild\ndecode 101\n");
            assertEquals("\u0000가\u0000\n", decoded.output());
            assertEquals(3L, decoded.decodedChars());
        });
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("exact stats output", () -> {
            RunResult result = runScript("text abracadabra\nbuild\nencode\n"
                    + "decode 01101110100010101101110\n");
            assertEquals(
                    "operations            4\n"
                    + "builds                1\n"
                    + "heapPushes            9\n"
                    + "heapPops              8\n"
                    + "comparisons           17\n"
                    + "merges                4\n"
                    + "encodes               1\n"
                    + "decodes               1\n"
                    + "encodedBits           23\n"
                    + "decodedChars          11\n"
                    + "symbolCount           5\n"
                    + "treeNodes             9\n"
                    + "lastCodeLength        23\n", Report.renderStats(result));
        });
        check("dash before first encode", () -> {
            RunResult result = runScript("text ab\nbuild\n");
            assertTrue(Report.renderStats(result).endsWith("lastCodeLength        -\n"),
                    Report.renderStats(result));
        });
        check("stats keys padded to 20 columns", () -> {
            RunResult result = runScript("text ab\nbuild\nencode\n");
            for (String line : Report.renderStats(result).split("\n")) {
                assertEquals(22, line.length() >= 22 ? 22 : -1);
                assertEquals("  ", line.substring(20, 22));
                assertTrue(line.substring(0, 20).trim().length() <= 20, line);
            }
        });
        check("json parses and matches fields", () -> {
            RunResult result = runScript("text abracadabra\nbuild\nencode\n"
                    + "decode 01101110100010101101110\n");
            String json = Report.renderJson(result);
            assertEquals("{\n"
                    + "  \"operations\": 4,\n"
                    + "  \"builds\": 1,\n"
                    + "  \"heapPushes\": 9,\n"
                    + "  \"heapPops\": 8,\n"
                    + "  \"comparisons\": 17,\n"
                    + "  \"merges\": 4,\n"
                    + "  \"encodes\": 1,\n"
                    + "  \"decodes\": 1,\n"
                    + "  \"encodedBits\": 23,\n"
                    + "  \"decodedChars\": 11,\n"
                    + "  \"symbolCount\": 5,\n"
                    + "  \"treeNodes\": 9,\n"
                    + "  \"lastCodeLength\": 23\n"
                    + "}\n", json);
        });
        check("json null before first encode", () -> {
            RunResult result = runScript("text ab\nbuild\n");
            assertTrue(Report.renderJson(result).endsWith("  \"lastCodeLength\": null\n}\n"),
                    Report.renderJson(result));
        });
        check("json quote", () -> {
            assertEquals("\"abc\"", Report.jsonQuote("abc"));
            assertEquals("\"가👋\"", Report.jsonQuote("가👋"));
            assertEquals("\"a\\\"b\"", Report.jsonQuote("a\"b"));
            assertEquals("\"a\\\\b\"", Report.jsonQuote("a\\b"));
            assertEquals("\"\\n\\r\\t\\b\\f\"", Report.jsonQuote("\n\r\t\b\f"));
            assertEquals("\"\\u0000\\u001f\"", Report.jsonQuote("\u0000\u001f"));
        });
    }

    // -- CLI usage ----------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse args defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "json");
            assertFalse(options.asStats(), "stats");
            assertFalse(options.wantHelp(), "help");
        });
        check("parse args flags", () -> {
            assertTrue(Cli.parseArgs(new String[] {"--json"}).asJson(), "json");
            assertTrue(Cli.parseArgs(new String[] {"--stats"}).asStats(), "stats");
        });
        check("options after file and double dash", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.huff", "--stats"});
            assertEquals("script.huff", options.file());
            assertTrue(options.asStats(), "stats");
            Cli.Options literal = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", literal.file());
            assertFalse(literal.asStats(), "stats off");
        });
        check("dash means stdin", () ->
                assertEquals("-", Cli.parseArgs(new String[] {"-"}).file()));
        check("help skips file count validation", () ->
                assertTrue(Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp(), "help"));
        check("unknown option raises even with help", () -> {
            try {
                Cli.parseArgs(new String[] {"--help", "--bogus"});
                throw new AssertionError("expected exception");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '--bogus'.", e.getMessage());
            }
        });
        check("too many files", () -> {
            try {
                Cli.parseArgs(new String[] {"a.huff", "b.huff"});
                throw new AssertionError("expected exception");
            } catch (Cli.UsageException e) {
                assertEquals("expected at most one input file, got 2.", e.getMessage());
            }
        });
        check("json and stats conflict", () -> {
            try {
                Cli.parseArgs(new String[] {"--json", "--stats"});
                throw new AssertionError("expected exception");
            } catch (Cli.UsageException e) {
                assertEquals("options '--json' and '--stats' cannot be used together.",
                        e.getMessage());
            }
        });
        check("help output", () -> {
            CliResult result = cli("--help");
            assertEquals(0, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
            assertEquals(result.out(), cli("-h").out());
        });
        check("usage error output", () -> {
            CliResult result = cli("--bogus");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'huffops --help' for more information.\n", result.err());
        });
        check("usage conflict output", () -> {
            CliResult result = cli("--json", "--stats");
            assertEquals(2, result.status());
            assertTrue(result.err().contains("cannot be used together"), result.err());
        });
    }

    // -- CLI runs -----------------------------------------------------------

    private static void cliRunChecks() {
        check("stdin default", () -> {
            CliResult result = cliScript("text abracadabra\nbuild\nencode\n");
            assertEquals(0, result.status());
            assertEquals("01101110100010101101110\n", result.out());
            assertEquals("", result.err());
        });
        check("stdin dash", () -> {
            CliResult result = cli(new String[] {"-"},
                    "text ab\nbuild\ncodes\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertEquals("a (U+0061, freq=1): 0\nb (U+0062, freq=1): 1\n", result.out());
        });
        check("stats flag", () -> {
            CliResult result = cli(new String[] {"--stats"},
                    "text ab\nbuild\nencode\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().startsWith("operations            3\n"), result.out());
            assertTrue(result.out().contains("lastCodeLength        2\n"), result.out());
            assertEquals("", result.err());
        });
        check("json flag", () -> {
            CliResult result = cli(new String[] {"--json"},
                    "text ab\nbuild\nencode\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(0, result.status());
            assertTrue(result.out().contains("\"lastCodeLength\": 2"), result.out());
        });
        check("json without encode has null", () -> {
            CliResult result = cli(new String[] {"--json"},
                    "text ab\nbuild\n".getBytes(StandardCharsets.UTF_8));
            assertTrue(result.out().contains("\"lastCodeLength\": null"), result.out());
        });
        check("file argument", () -> {
            Path path = write("script.huff", "text ab\nbuild\nencode\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(0, result.status());
            assertEquals("01\n", result.out());
            assertEquals("", result.err());
        });
        check("missing file", () -> {
            CliResult result = cli("no-such-file.huff");
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith("Error: cannot read 'no-such-file.huff': "),
                    result.err());
        });
        check("directory as script", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    result.err());
        });
        check("invalid utf8 file", () -> {
            byte[] data = "text a\nbuild\n".getBytes(StandardCharsets.UTF_8);
            byte[] bad = Arrays.copyOf(data, data.length + 1);
            bad[data.length] = (byte) 0xFF;
            Path path = write("bad.huff", bad);
            CliResult result = cli(path.toString());
            assertEquals(3, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset "
                    + data.length + ").\n", result.err());
        });
        check("script syntax error has file line column", () -> {
            Path path = write("bad-syntax.huff", "text ab\n  bogus x\n".getBytes(
                    StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: " + path + ": line 2, column 3: unknown command 'bogus'.\n",
                    result.err());
        });
        check("runtime error has position and no partial stdout", () -> {
            CliResult result = cliScript("text ab\nbuild\ncodes\nencode z\n");
            assertEquals(2, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 4, column 1: symbol z (U+007A) is not in the "
                    + "frequency table.\n", result.err());
        });
        check("syntax error wins over earlier runtime error", () -> {
            CliResult result = cliScript("build\nbogus\n");
            assertEquals(2, result.status());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n",
                    result.err());
        });
        check("BOM and CRLF", () -> {
            byte[] header = new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            byte[] body = "text ab\r\nbuild\r\nencode\r\n".getBytes(StandardCharsets.UTF_8);
            byte[] data = new byte[header.length + body.length];
            System.arraycopy(header, 0, data, 0, header.length);
            System.arraycopy(body, 0, data, header.length, body.length);
            CliResult result = cli(new String[0], data);
            assertEquals(0, result.status());
            assertEquals("01\n", result.out());
            assertEquals("", result.err());
        });
        check("bare CR", () -> {
            CliResult result = cliScript("text ab\rbuild\rencode\r");
            assertEquals(0, result.status());
            assertEquals("01\n", result.out());
        });
        check("missing final newline", () -> {
            CliResult result = cliScript("text ab\nbuild\nencode");
            assertEquals(0, result.status());
            assertEquals("01\n", result.out());
        });
        check("empty input", () -> {
            CliResult result = cliScript("");
            assertEquals(0, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
        check("unicode round trip via CLI", () -> {
            String text = "가나가👋\ue000가";
            CliResult encoded = cliScript("text " + text + "\nbuild\nencode\n");
            assertEquals(0, encoded.status());
            String bits = encoded.out().trim();
            CliResult decoded = cliScript("text " + text + "\nbuild\ndecode " + bits + "\n");
            assertEquals(0, decoded.status());
            assertEquals(text + "\n", decoded.out());
            assertEquals("", decoded.err());
        });
        check("embedded NUL round trip via CLI", () -> {
            byte[] script = new byte[] {'t', 'e', 'x', 't', ' ', 'a', 0, 'a', '\n', 'b', 'u',
                'i', 'l', 'd', '\n', 'e', 'n', 'c', 'o', 'd', 'e', '\n'};
            CliResult encoded = cli(new String[0], script);
            assertEquals(0, encoded.status());
            String bits = encoded.out().trim();
            byte[] decodeScript = new byte[] {'t', 'e', 'x', 't', ' ', 'a', 0, 'a', '\n', 'b',
                'u', 'i', 'l', 'd', '\n', 'd', 'e', 'c', 'o', 'd', 'e', ' '};
            byte[] full = new byte[decodeScript.length + bits.length() + 1];
            System.arraycopy(decodeScript, 0, full, 0, decodeScript.length);
            System.arraycopy(bits.getBytes(StandardCharsets.UTF_8), 0, full,
                    decodeScript.length, bits.length());
            full[full.length - 1] = '\n';
            CliResult decoded = cli(new String[0], full);
            assertEquals(0, decoded.status());
            assertEquals("a\u0000a\n", decoded.out());
        });
        check("error message with NUL bytes", () -> {
            byte[] script = new byte[] {'b', 'u', 'i', 'l', 'd', '\n', 0};
            // A NUL byte is a valid UTF-8 code point, so this is an unknown command line.
            CliResult result = cli(new String[0], script);
            assertEquals(2, result.status());
            assertTrue(result.err().startsWith("Error: <stdin>: line 2, column 1: unknown command '"),
                    result.err());
            assertTrue(result.err().indexOf('\u0000') >= 0, "NUL kept in error message");
        });
    }

    private static void cliInputChecks() {
        check("help ignores file args", () ->
                assertEquals(0, cli("a", "b", "--help").status()));
    }
}
