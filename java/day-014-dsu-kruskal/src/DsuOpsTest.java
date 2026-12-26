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
 * Day 14 — tests for the disjoint-set union, the hand-written merge sort,
 * Kruskal, source decoding, script parsing, the engine, the two reports and
 * the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out DsuOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class DsuOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private DsuOpsTest() {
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
        tempDir = Files.createTempDirectory("dsuops-test-");
        stateChecks();
        findChecks();
        unionChecks();
        componentsChecks();
        edgeChecks();
        mstChecks();
        sortChecks();
        dumpChecks();
        clearChecks();
        randomizedChecks();
        stressChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
        formatChecks();
        reportChecks();
        jsonChecks();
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

    private static void assertDsuError(Check body, String expectedMessage) {
        try {
            body.run();
        } catch (DsuException e) {
            if (!expectedMessage.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected DsuException but got " + thrown);
        }
        throw new AssertionError("expected DsuException to be thrown");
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

    private static DisjointSetUnion withVertices(String... names) {
        DisjointSetUnion dsu = new DisjointSetUnion();
        for (String name : names) {
            dsu.add(name);
        }
        return dsu;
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

    private static Path write(String name, byte[] data) throws IOException {
        Path path = tempDir.resolve(name);
        Files.write(path, data);
        return path;
    }

    // -- state --------------------------------------------------------------

    private static void stateChecks() {
        check("empty state", () -> {
            DisjointSetUnion dsu = new DisjointSetUnion();
            assertEquals(0, dsu.vertexCount());
            assertEquals(0, dsu.edgeCount());
            assertEquals(0, dsu.componentCount());
            assertEquals(null, dsu.lastMstWeight());
            assertEquals(0L, dsu.adds());
            assertEquals(0L, dsu.unions());
            assertEquals(0L, dsu.noops());
            assertEquals(0L, dsu.finds());
            assertEquals(0L, dsu.findSteps());
            assertEquals(0L, dsu.pathCompressions());
            assertEquals(0L, dsu.mstRuns());
            assertEquals(0L, dsu.sorts());
            assertEquals(0L, dsu.comparisons());
            assertEquals(0L, dsu.edgesExamined());
            assertEquals(0L, dsu.edgesAccepted());
        });

        check("add creates a singleton", () -> {
            DisjointSetUnion dsu = new DisjointSetUnion();
            dsu.add("a");
            dsu.add("b");
            assertEquals(2, dsu.vertexCount());
            assertEquals(2, dsu.componentCount());
            assertEquals(0, dsu.parentAt(0));
            assertEquals(1, dsu.parentAt(1));
            assertEquals(1, dsu.sizeAt(0));
            assertEquals(1, dsu.sizeAt(1));
            assertEquals(2L, dsu.adds());
            assertEquals("a", dsu.nameAt(0));
            assertEquals("b", dsu.nameAt(1));
        });

        check("add duplicate is rejected", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            assertDsuError(() -> dsu.add("a"), "vertex 'a' already exists.");
            assertEquals(2, dsu.vertexCount());
            assertEquals(2L, dsu.adds());
        });

        check("vertices keep insertion order", () -> {
            DisjointSetUnion dsu = withVertices("c", "a", "b");
            assertEquals("c", dsu.nameAt(0));
            assertEquals("a", dsu.nameAt(1));
            assertEquals("b", dsu.nameAt(2));
            assertEquals(1, dsu.parentAt(1));
        });

        check("missing vertex messages", () -> {
            DisjointSetUnion dsu = withVertices("a");
            assertDsuError(() -> dsu.find("z"), "vertex 'z' does not exist.");
            assertDsuError(() -> dsu.union("a", "z"), "vertex 'z' does not exist.");
            assertDsuError(() -> dsu.same("z", "a"), "vertex 'z' does not exist.");
            assertDsuError(() -> dsu.sizeOf("z"), "vertex 'z' does not exist.");
            assertDsuError(() -> dsu.addEdge("z", "a", 1L), "vertex 'z' does not exist.");
            assertDsuError(() -> dsu.addEdge("a", "z", 1L), "vertex 'z' does not exist.");
        });

        check("missing first argument wins", () -> {
            DisjointSetUnion dsu = withVertices("b");
            assertDsuError(() -> dsu.union("x", "y"), "vertex 'x' does not exist.");
            assertEquals(0L, dsu.finds());
        });

        check("unicode names are distinct", () -> {
            DisjointSetUnion dsu = withVertices("a", "A", "가", "👋", "\ue000", "a\u0000b", "a\u0000c");
            assertEquals(7, dsu.vertexCount());
            assertDsuError(() -> dsu.add("가"), "vertex '가' already exists.");
            assertEquals("A", dsu.components().get(0).get(0));
        });
    }

    // -- find ---------------------------------------------------------------

    private static void findChecks() {
        check("find singleton", () -> {
            DisjointSetUnion dsu = withVertices("a");
            assertEquals("a", dsu.find("a"));
            assertEquals(1L, dsu.finds());
            assertEquals(0L, dsu.findSteps());
            assertEquals(0L, dsu.pathCompressions());
        });

        check("find after union", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.union("a", "b");
            assertEquals("a", dsu.find("a"));
            assertEquals("a", dsu.find("b"));
        });

        check("find counts every call", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.union("a", "b");
            assertEquals(2L, dsu.finds());
            dsu.find("b");
            assertEquals(3L, dsu.finds());
            dsu.same("a", "b");
            assertEquals(5L, dsu.finds());
            dsu.sizeOf("b");
            assertEquals(6L, dsu.finds());
            dsu.components();
            assertEquals(8L, dsu.finds());
        });

        check("path compression flattens a chain", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d", "e", "f", "g", "h");
            dsu.union("a", "b");
            dsu.union("c", "d");
            dsu.union("a", "c");
            dsu.union("e", "f");
            dsu.union("g", "h");
            dsu.union("e", "g");
            dsu.union("a", "e");
            assertEquals(2, dsu.parentAt(3)); // d -> c -> a
            assertEquals(6, dsu.parentAt(7)); // h -> g -> e -> a
            long steps = dsu.findSteps();
            long compressions = dsu.pathCompressions();
            assertEquals("a", dsu.find("h"));
            assertEquals(3L, dsu.findSteps() - steps);
            assertEquals(2L, dsu.pathCompressions() - compressions);
            assertEquals(0, dsu.parentAt(7));
            assertEquals(0, dsu.parentAt(6));
            assertEquals(0, dsu.parentAt(4));
            assertEquals("a", dsu.find("h"));
            assertEquals(4L, dsu.findSteps() - steps);
            assertEquals(2L, dsu.pathCompressions() - compressions);
        });

        check("depth two compresses one link", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            dsu.union("a", "b");
            dsu.union("c", "d");
            dsu.union("a", "c");
            assertEquals(2, dsu.parentAt(3));
            assertEquals("a", dsu.find("d"));
            assertEquals(0, dsu.parentAt(3));
            assertEquals(0, dsu.parentAt(2));
        });

        check("no compression on a single hop", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.union("a", "b");
            long steps = dsu.findSteps();
            long compressions = dsu.pathCompressions();
            dsu.find("b");
            assertEquals(1L, dsu.findSteps() - steps);
            assertEquals(compressions, dsu.pathCompressions());
        });

        check("same", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.union("a", "b");
            assertTrue(dsu.same("a", "b"), "a and b are joined");
            assertTrue(dsu.same("b", "a"), "b and a are joined");
            assertFalse(dsu.same("a", "c"), "a and c are apart");
            assertEquals(8L, dsu.finds());
        });

        check("sizeOf", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.union("a", "b");
            assertEquals(2, dsu.sizeOf("a"));
            assertEquals(2, dsu.sizeOf("b"));
            assertEquals(1, dsu.sizeOf("c"));
        });
    }

    // -- union --------------------------------------------------------------

    private static void unionChecks() {
        check("union by size attaches smaller under larger", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.union("a", "b");
            dsu.union("c", "a");
            assertEquals("a", dsu.find("c"));
            assertEquals(3, dsu.sizeOf("a"));
            assertEquals(2L, dsu.unions());
            assertEquals(1, dsu.componentCount());
        });

        check("tie break prefers smaller index", () -> {
            DisjointSetUnion dsu = withVertices("z", "y", "b", "a");
            dsu.union("z", "y");
            dsu.union("b", "a");
            dsu.union("a", "b");
            assertEquals("z", dsu.find("y"));
            assertEquals("b", dsu.find("a"));
            dsu.union("a", "z");
            assertEquals("z", dsu.find("a"));
            assertEquals("z", dsu.find("y"));
            assertEquals("z", dsu.find("b"));
            assertEquals(4, dsu.sizeOf("a"));
        });

        check("tie break independent of argument order", () -> {
            DisjointSetUnion left = withVertices("m", "n");
            left.union("m", "n");
            DisjointSetUnion right = withVertices("m", "n");
            right.union("n", "m");
            assertEquals("m", left.find("n"));
            assertEquals("m", right.find("n"));
        });

        check("noop union", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.union("a", "b");
            dsu.union("b", "a");
            dsu.union("a", "a");
            assertEquals(1L, dsu.unions());
            assertEquals(2L, dsu.noops());
            assertEquals(1, dsu.componentCount());
        });

        check("union of a vertex with itself", () -> {
            DisjointSetUnion dsu = withVertices("a");
            dsu.union("a", "a");
            assertEquals(0L, dsu.unions());
            assertEquals(1L, dsu.noops());
            assertEquals(1, dsu.componentCount());
            assertEquals(2L, dsu.finds());
        });

        check("union by size keeps depth logarithmic", () -> {
            String[] names = new String[64];
            for (int index = 0; index < 64; index++) {
                names[index] = String.format("v%03d", index);
            }
            DisjointSetUnion dsu = withVertices(names);
            int step = 1;
            while (step < 64) {
                for (int start = 0; start < 64; start += 2 * step) {
                    dsu.union(names[start], names[start + step]);
                }
                step *= 2;
            }
            assertEquals(1, dsu.componentCount());
            int deepest = 0;
            for (int vertex = 0; vertex < 64; vertex++) {
                int depth = 0;
                int node = vertex;
                while (dsu.parentAt(node) != node) {
                    node = dsu.parentAt(node);
                    depth++;
                }
                deepest = Math.max(deepest, depth);
            }
            assertTrue(deepest <= 6, "deepest " + deepest);
            assertEquals(63L, dsu.unions());
            assertEquals(0L, dsu.noops());
        });

        check("component count tracks unions", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            assertEquals(4, dsu.componentCount());
            dsu.union("a", "b");
            assertEquals(3, dsu.componentCount());
            dsu.union("b", "c");
            assertEquals(2, dsu.componentCount());
            dsu.union("a", "c");
            assertEquals(2, dsu.componentCount());
            dsu.union("c", "d");
            assertEquals(1, dsu.componentCount());
        });
    }

    // -- components ---------------------------------------------------------

    private static void componentsChecks() {
        check("components empty", () ->
                assertEquals(List.of(), new DisjointSetUnion().components()));

        check("components sorted members and groups", () -> {
            DisjointSetUnion dsu = withVertices("c", "a", "b", "e", "d");
            dsu.union("c", "b");
            dsu.union("a", "c");
            dsu.union("e", "d");
            assertEquals(List.of(List.of("a", "b", "c"), List.of("d", "e")), dsu.components());
        });

        check("components ordered by smallest member", () -> {
            DisjointSetUnion dsu = withVertices("d", "b", "c", "a");
            dsu.union("d", "c");
            dsu.union("b", "a");
            assertEquals(List.of(List.of("a", "b"), List.of("c", "d")), dsu.components());
        });

        check("components code point order", () -> {
            DisjointSetUnion dsu = withVertices("👋", "\ue000", "가", "A");
            dsu.union("👋", "가");
            dsu.union("\ue000", "A");
            assertEquals(List.of(List.of("A", "\ue000"), List.of("가", "👋")), dsu.components());
        });

        check("components compresses paths", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            dsu.union("a", "b");
            dsu.union("c", "d");
            dsu.union("a", "c");
            assertEquals(2, dsu.parentAt(3));
            dsu.components();
            assertEquals(0, dsu.parentAt(3));
            assertEquals(0, dsu.parentAt(2));
        });
    }

    // -- edges --------------------------------------------------------------

    private static void edgeChecks() {
        check("edge recorded normalised", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("b", "a", 5L);
            assertEquals(1, dsu.edgeCount());
            DisjointSetUnion.Edge edge = dsu.edgeAt(0);
            assertEquals("a", dsu.nameAt(edge.u()));
            assertEquals("b", dsu.nameAt(edge.v()));
            assertEquals(5L, edge.weight());
        });

        check("edge code point normalisation", () -> {
            DisjointSetUnion dsu = withVertices("👋", "\ue000", "가");
            dsu.addEdge("👋", "가", 1L);
            assertEquals("가", dsu.nameAt(dsu.edgeAt(0).u()));
            assertEquals("👋", dsu.nameAt(dsu.edgeAt(0).v()));
            dsu.addEdge("\ue000", "👋", 2L);
            assertEquals("\ue000", dsu.nameAt(dsu.edgeAt(1).u()));
            assertEquals("👋", dsu.nameAt(dsu.edgeAt(1).v()));
        });

        check("self loop rejected", () -> {
            DisjointSetUnion dsu = withVertices("a");
            assertDsuError(() -> dsu.addEdge("a", "a", 3L), "self-loop on 'a' is not allowed.");
            assertEquals(0, dsu.edgeCount());
        });

        check("self loop on a missing vertex reports missing", () -> {
            DisjointSetUnion dsu = withVertices("a");
            assertDsuError(() -> dsu.addEdge("z", "z", 3L), "vertex 'z' does not exist.");
        });

        check("parallel edges are kept", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 4L);
            dsu.addEdge("b", "a", 2L);
            assertEquals(2, dsu.edgeCount());
            assertEquals("[a-b(2)] = 2", dsu.mst());
            assertEquals(2L, dsu.edgesExamined());
            assertEquals(1L, dsu.edgesAccepted());
        });

        check("zero weight edge", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 0L);
            assertEquals("[a-b(0)] = 0", dsu.mst());
            assertEquals(0L, dsu.lastMstWeight());
        });
    }

    // -- mst ----------------------------------------------------------------

    private static void mstChecks() {
        check("mst empty graph", () -> {
            DisjointSetUnion dsu = new DisjointSetUnion();
            assertEquals("[] = 0", dsu.mst());
            assertEquals(0L, dsu.lastMstWeight());
            assertEquals(1L, dsu.mstRuns());
            assertEquals(1L, dsu.sorts());
            assertEquals(0L, dsu.comparisons());
        });

        check("mst single vertex", () -> {
            DisjointSetUnion dsu = withVertices("a");
            assertEquals("[] = 0", dsu.mst());
            assertEquals(0L, dsu.edgesExamined());
            assertEquals(0L, dsu.edgesAccepted());
        });

        check("mst two vertices without edges is disconnected", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            assertEquals("[] = 0 (disconnected: 2 components)", dsu.mst());
        });

        check("mst triangle", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("b", "c", 2L);
            dsu.addEdge("a", "c", 3L);
            assertEquals("[a-b(1), b-c(2)] = 3", dsu.mst());
            assertEquals(3L, dsu.lastMstWeight());
            assertEquals(3L, dsu.edgesExamined());
            assertEquals(2L, dsu.edgesAccepted());
            assertEquals(1L, dsu.mstRuns());
            assertEquals(1L, dsu.sorts());
        });

        check("mst orders by weight then endpoints", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("b", "c", 1L);
            dsu.addEdge("a", "c", 1L);
            dsu.addEdge("a", "b", 1L);
            assertEquals("[a-b(1), a-c(1)] = 2", dsu.mst());
            assertEquals(3L, dsu.edgesExamined());
            assertEquals(2L, dsu.edgesAccepted());
        });

        check("mst does not mutate the interactive dsu", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.union("a", "b");
            dsu.addEdge("a", "c", 4L);
            dsu.addEdge("b", "c", 1L);
            int[] parents = {dsu.parentAt(0), dsu.parentAt(1), dsu.parentAt(2)};
            int[] sizes = {dsu.sizeAt(0), dsu.sizeAt(1), dsu.sizeAt(2)};
            long[] counters = {dsu.finds(), dsu.findSteps(), dsu.pathCompressions(),
                dsu.unions(), dsu.noops()};
            assertEquals("[b-c(1), a-c(4)] = 5", dsu.mst());
            assertEquals(parents[0], dsu.parentAt(0));
            assertEquals(parents[1], dsu.parentAt(1));
            assertEquals(parents[2], dsu.parentAt(2));
            assertEquals(sizes[0], dsu.sizeAt(0));
            assertEquals(sizes[1], dsu.sizeAt(1));
            assertEquals(sizes[2], dsu.sizeAt(2));
            assertEquals(counters[0], dsu.finds());
            assertEquals(counters[1], dsu.findSteps());
            assertEquals(counters[2], dsu.pathCompressions());
            assertEquals(counters[3], dsu.unions());
            assertEquals(counters[4], dsu.noops());
            assertTrue(dsu.same("a", "b"), "a and b still joined");
            assertFalse(dsu.same("a", "c"), "a and c still apart");
            assertEquals(2, dsu.componentCount());
        });

        check("mst disconnected forest", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d", "e");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("c", "d", 2L);
            dsu.addEdge("d", "e", 3L);
            assertEquals("[a-b(1), c-d(2), d-e(3)] = 6 (disconnected: 2 components)", dsu.mst());
            assertEquals(6L, dsu.lastMstWeight());
        });

        check("mst cycle edges skipped", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("b", "c", 2L);
            dsu.addEdge("c", "d", 3L);
            dsu.addEdge("d", "a", 4L);
            dsu.addEdge("a", "c", 5L);
            assertEquals("[a-b(1), b-c(2), c-d(3)] = 6", dsu.mst());
            assertEquals(5L, dsu.edgesExamined());
            assertEquals(3L, dsu.edgesAccepted());
        });

        check("mst multiple runs accumulate counters", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("a", "b", 3L);
            dsu.mst();
            long comparisons = dsu.comparisons();
            dsu.addEdge("b", "c", 1L);
            assertEquals("[b-c(1), a-b(3)] = 4", dsu.mst());
            assertEquals(2L, dsu.mstRuns());
            assertEquals(2L, dsu.sorts());
            assertEquals(3L, dsu.edgesExamined());
            assertEquals(3L, dsu.edgesAccepted());
            assertTrue(dsu.comparisons() > comparisons, "comparisons grew");
            assertEquals(4L, dsu.lastMstWeight());
        });

        check("mst last weight after disconnected run", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("a", "b", 7L);
            assertEquals("[a-b(7)] = 7 (disconnected: 2 components)", dsu.mst());
            assertEquals(7L, dsu.lastMstWeight());
        });

        check("mst single edge at max weight", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", DisjointSetUnion.MAX_WEIGHT);
            assertEquals("[a-b(9223372036854775807)] = 9223372036854775807", dsu.mst());
            assertEquals(Long.MAX_VALUE, dsu.lastMstWeight());
        });

        check("mst exact boundary does not overflow", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("a", "b", DisjointSetUnion.MAX_WEIGHT - 1);
            dsu.addEdge("b", "c", 1L);
            assertEquals("[b-c(1), a-b(9223372036854775806)] = 9223372036854775807", dsu.mst());
            assertEquals(Long.MAX_VALUE, dsu.lastMstWeight());
        });

        check("mst overflow raises", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("a", "b", DisjointSetUnion.MAX_WEIGHT);
            dsu.addEdge("b", "c", 1L);
            assertDsuError(dsu::mst, "total weight overflow on edge 'a-b'.");
        });

        check("mst overflow skips cycle edges", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("b", "c", 1L);
            dsu.addEdge("a", "c", DisjointSetUnion.MAX_WEIGHT);
            assertEquals("[a-b(1), b-c(1)] = 2", dsu.mst());
        });

        check("mst overflow message uses code point names", () -> {
            DisjointSetUnion dsu = withVertices("가", "나", "다");
            dsu.addEdge("가", "나", DisjointSetUnion.MAX_WEIGHT);
            dsu.addEdge("나", "다", 1L);
            assertDsuError(dsu::mst, "total weight overflow on edge '가-나'.");
        });

        check("mst isolated vertices count as components", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            dsu.addEdge("b", "c", 5L);
            assertEquals("[b-c(5)] = 5 (disconnected: 3 components)", dsu.mst());
        });

        check("mst unicode edge names", () -> {
            DisjointSetUnion dsu = withVertices("가", "👋", "\ue000");
            dsu.addEdge("👋", "가", 2L);
            dsu.addEdge("\ue000", "👋", 1L);
            assertEquals("[\ue000-👋(1), 가-👋(2)] = 3", dsu.mst());
        });
    }

    // -- sort ---------------------------------------------------------------

    private static void sortChecks() {
        check("sort orders weights", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c");
            dsu.addEdge("b", "c", 3L);
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("a", "c", 2L);
            assertEquals("[a-b(1), a-c(2)] = 3", dsu.mst());
        });

        check("sort orders endpoints for equal weights", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            dsu.addEdge("c", "d", 1L);
            dsu.addEdge("b", "c", 1L);
            dsu.addEdge("a", "d", 1L);
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("a", "c", 1L);
            assertEquals("[a-b(1), a-c(1), a-d(1)] = 3", dsu.mst());
            assertEquals(5L, dsu.edgesExamined());
            assertEquals(3L, dsu.edgesAccepted());
        });

        check("sort comparison count for two edges", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("b", "a", 1L);
            dsu.mst();
            assertEquals(1L, dsu.comparisons());
        });

        check("sort comparison count for reverse input", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 4L);
            dsu.addEdge("a", "b", 3L);
            dsu.addEdge("a", "b", 2L);
            dsu.addEdge("a", "b", 1L);
            assertEquals("[a-b(1)] = 1", dsu.mst());
            assertEquals(4L, dsu.comparisons());
        });

        check("sort comparison count for sorted input", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("a", "b", 2L);
            dsu.addEdge("a", "b", 3L);
            dsu.addEdge("a", "b", 4L);
            dsu.mst();
            assertEquals(4L, dsu.comparisons());
        });

        check("sort comparison count for odd count", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 3L);
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("a", "b", 2L);
            assertEquals("[a-b(1)] = 1", dsu.mst());
            assertEquals(3L, dsu.comparisons());
        });

        check("sort is stable for equal keys", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("a", "b", 1L);
            dsu.addEdge("a", "b", 1L);
            dsu.mst();
            // Stable merge sort on three equal keys: width 1 compares 1 pair,
            // width 2 compares twice (the right run is never strictly smaller,
            // so the left run is taken until it is exhausted).
            assertEquals(3L, dsu.comparisons());
            assertEquals(3L, dsu.edgesExamined());
            assertEquals(1L, dsu.edgesAccepted());
        });
    }

    // -- dump and clear -----------------------------------------------------

    private static void dumpChecks() {
        check("dump empty", () ->
                assertEquals(List.of(), new DisjointSetUnion().dumpLines()));

        check("dump shows parent, component size and root", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d", "e", "f", "g", "h");
            dsu.union("a", "b");
            dsu.union("c", "d");
            dsu.union("a", "c");
            dsu.union("e", "f");
            dsu.union("g", "h");
            dsu.union("e", "g");
            dsu.union("a", "e");
            assertEquals(List.of(
                    "a: parent=a, size=8, root=a",
                    "b: parent=a, size=8, root=a",
                    "c: parent=a, size=8, root=a",
                    "d: parent=c, size=8, root=a",
                    "e: parent=a, size=8, root=a",
                    "f: parent=e, size=8, root=a",
                    "g: parent=e, size=8, root=a",
                    "h: parent=g, size=8, root=a"), dsu.dumpLines());
        });

        check("dump is read only", () -> {
            DisjointSetUnion dsu = withVertices("a", "b", "c", "d");
            dsu.union("a", "b");
            dsu.union("c", "d");
            dsu.union("a", "c");
            int[] parents = {dsu.parentAt(0), dsu.parentAt(1), dsu.parentAt(2), dsu.parentAt(3)};
            long[] counters = {dsu.finds(), dsu.findSteps(), dsu.pathCompressions()};
            dsu.dumpLines();
            assertEquals(parents[0], dsu.parentAt(0));
            assertEquals(parents[1], dsu.parentAt(1));
            assertEquals(parents[2], dsu.parentAt(2));
            assertEquals(parents[3], dsu.parentAt(3));
            assertEquals(counters[0], dsu.finds());
            assertEquals(counters[1], dsu.findSteps());
            assertEquals(counters[2], dsu.pathCompressions());
        });

        check("dump keeps insertion order", () -> {
            DisjointSetUnion dsu = withVertices("z", "a");
            assertEquals(List.of(
                    "z: parent=z, size=1, root=z",
                    "a: parent=a, size=1, root=a"), dsu.dumpLines());
        });
    }

    private static void clearChecks() {
        check("clear resets state and keeps counters", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.union("a", "b");
            dsu.addEdge("a", "b", 2L);
            dsu.mst();
            long[] counters = {dsu.adds(), dsu.unions(), dsu.noops(), dsu.finds(),
                dsu.findSteps(), dsu.pathCompressions(), dsu.mstRuns(), dsu.sorts(),
                dsu.comparisons(), dsu.edgesExamined(), dsu.edgesAccepted()};
            dsu.clear();
            assertEquals(0, dsu.vertexCount());
            assertEquals(0, dsu.edgeCount());
            assertEquals(0, dsu.componentCount());
            assertEquals(null, dsu.lastMstWeight());
            assertEquals(0L, dsu.adds() - counters[0]);
            assertEquals(0L, dsu.unions() - counters[1]);
            assertEquals(0L, dsu.noops() - counters[2]);
            assertEquals(0L, dsu.finds() - counters[3]);
            assertEquals(0L, dsu.findSteps() - counters[4]);
            assertEquals(0L, dsu.pathCompressions() - counters[5]);
            assertEquals(0L, dsu.mstRuns() - counters[6]);
            assertEquals(0L, dsu.sorts() - counters[7]);
            assertEquals(0L, dsu.comparisons() - counters[8]);
            assertEquals(0L, dsu.edgesExamined() - counters[9]);
            assertEquals(0L, dsu.edgesAccepted() - counters[10]);
        });

        check("clear allows reuse", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.union("a", "b");
            dsu.clear();
            dsu.add("a");
            dsu.add("b");
            assertEquals(2, dsu.componentCount());
            assertFalse(dsu.same("a", "b"), "fresh sets after clear");
            assertEquals(1, dsu.sizeOf("a"));
        });

        check("mst after clear has no last weight", () -> {
            DisjointSetUnion dsu = withVertices("a", "b");
            dsu.addEdge("a", "b", 3L);
            dsu.mst();
            dsu.clear();
            assertEquals(null, dsu.lastMstWeight());
            assertDsuError(() -> dsu.find("a"), "vertex 'a' does not exist.");
        });
    }

    // -- randomized ---------------------------------------------------------

    private static void randomizedChecks() {
        check("random graphs match a reference kruskal", () -> {
            Random random = new Random(20261226L);
            for (int trial = 0; trial < 40; trial++) {
                int count = 1 + random.nextInt(14);
                String[] names = new String[count];
                for (int index = 0; index < count; index++) {
                    names[index] = String.format("v%02d", index);
                }
                DisjointSetUnion dsu = withVertices(names);
                int edgeCount = random.nextInt(count * 3 + 1);
                List<int[]> raw = new ArrayList<>();
                List<Long> weights = new ArrayList<>();
                for (int index = 0; index < edgeCount; index++) {
                    int left = random.nextInt(count);
                    int right = random.nextInt(count);
                    if (left == right) {
                        continue;
                    }
                    long weight = new long[] {0L, 1L, 2L, 3L, 5L, 8L, 13L, 1000L}[random.nextInt(8)];
                    dsu.addEdge(names[left], names[right], weight);
                    raw.add(new int[] {left, right});
                    weights.add(weight);
                }
                long expectedTotal = 0;
                int expectedAccepted = 0;
                int[] parent = new int[count];
                for (int index = 0; index < count; index++) {
                    parent[index] = index;
                }
                List<Integer> order = new ArrayList<>();
                for (int index = 0; index < raw.size(); index++) {
                    order.add(index);
                }
                // Insertion sort the small reference list by (weight, u, v).
                for (int index = 1; index < order.size(); index++) {
                    int value = order.get(index);
                    int position = index - 1;
                    while (position >= 0 && referenceBefore(raw.get(value), weights.get(value),
                            raw.get(order.get(position)), weights.get(order.get(position)))) {
                        order.set(position + 1, order.get(position));
                        position--;
                    }
                    order.set(position + 1, value);
                }
                for (int index : order) {
                    int left = raw.get(index)[0];
                    int right = raw.get(index)[1];
                    int leftRoot = referenceFind(parent, left);
                    int rightRoot = referenceFind(parent, right);
                    if (leftRoot == rightRoot) {
                        continue;
                    }
                    parent[leftRoot] = rightRoot;
                    expectedTotal += weights.get(index);
                    expectedAccepted++;
                }
                String line = dsu.mst();
                assertEquals(expectedTotal, dsu.lastMstWeight());
                assertEquals((long) expectedAccepted, dsu.edgesAccepted());
                assertEquals((long) raw.size(), dsu.edgesExamined());
                assertTrue(line.startsWith("["), "starts with bracket: " + line);
                if (count >= 2 && expectedAccepted < count - 1) {
                    assertTrue(line.contains("disconnected"), "mentions disconnection: " + line);
                } else {
                    assertFalse(line.contains("disconnected"), "no disconnection: " + line);
                }
            }
        });

        check("random unions keep invariants", () -> {
            Random random = new Random(1414L);
            String[] names = new String[24];
            for (int index = 0; index < 24; index++) {
                names[index] = "k" + index;
            }
            DisjointSetUnion dsu = withVertices(names);
            for (int step = 0; step < 200; step++) {
                String left = names[random.nextInt(names.length)];
                String right = names[random.nextInt(names.length)];
                dsu.union(left, right);
                String rootLeft = dsu.find(left);
                String rootRight = dsu.find(right);
                assertEquals(rootLeft, rootRight);
                assertEquals(dsu.sizeOf(left), dsu.sizeOf(right));
                int rootIndex = -1;
                for (int index = 0; index < dsu.vertexCount(); index++) {
                    if (dsu.nameAt(index).equals(rootLeft)) {
                        rootIndex = index;
                    }
                }
                assertTrue(rootIndex >= 0, "root exists");
                assertEquals(rootIndex, dsu.parentAt(rootIndex));
            }
            assertEquals(200L, dsu.unions() + dsu.noops());
            assertEquals(dsu.componentCount(), dsu.components().size());
            int[] membersByRoot = new int[24];
            for (String name : names) {
                String root = dsu.find(name);
                int rootIndex = 0;
                for (int index = 0; index < 24; index++) {
                    if (names[index].equals(root)) {
                        rootIndex = index;
                    }
                }
                membersByRoot[rootIndex]++;
            }
            for (int index = 0; index < 24; index++) {
                if (membersByRoot[index] > 0) {
                    assertEquals(membersByRoot[index], dsu.sizeOf(names[index]));
                }
            }
        });
    }

    private static boolean referenceBefore(int[] left, long leftWeight, int[] right, long rightWeight) {
        if (leftWeight != rightWeight) {
            return leftWeight < rightWeight;
        }
        int leftLow = Math.min(left[0], left[1]);
        int rightLow = Math.min(right[0], right[1]);
        if (leftLow != rightLow) {
            return leftLow < rightLow;
        }
        return Math.max(left[0], left[1]) < Math.max(right[0], right[1]);
    }

    private static int referenceFind(int[] parent, int node) {
        while (parent[node] != node) {
            parent[node] = parent[parent[node]];
            node = parent[node];
        }
        return node;
    }

    // -- stress -------------------------------------------------------------

    private static void stressChecks() {
        check("chain of 600 vertices", () -> {
            int count = 600;
            StringBuilder script = new StringBuilder();
            for (int index = 0; index < count; index++) {
                script.append("add n").append(String.format("%03d", index)).append('\n');
            }
            for (int index = 1; index < count; index++) {
                script.append("edge n").append(String.format("%03d", index - 1))
                        .append(" n").append(String.format("%03d", index))
                        .append(" 1\n");
            }
            script.append("mst\n");
            RunResult result = runScript(script.toString());
            assertEquals((long) (count - 1), result.edgesAccepted());
            assertEquals((long) (count - 1), result.lastMstWeight());
            assertEquals(600, result.componentCount());
            String line = result.output();
            assertTrue(line.startsWith("[n000-n001(1), n001-n002(1), n002-n003(1)"), "prefix");
            assertTrue(line.endsWith("n598-n599(1)] = 599\n"), "suffix");
            assertEquals(count - 1, line.split(", ", -1).length);
        });

        check("union chain of 600 vertices collapses into one component", () -> {
            int count = 600;
            StringBuilder script = new StringBuilder();
            for (int index = 0; index < count; index++) {
                script.append("add n").append(String.format("%03d", index)).append('\n');
            }
            for (int index = 1; index < count; index++) {
                script.append("union n").append(String.format("%03d", index - 1))
                        .append(" n").append(String.format("%03d", index)).append('\n');
            }
            script.append("components\nsize n599\nfind n599\n");
            RunResult result = runScript(script.toString());
            assertEquals(1, result.componentCount());
            assertEquals(599L, result.unions());
            StringBuilder expected = new StringBuilder("[[");
            for (int index = 0; index < count; index++) {
                if (index > 0) {
                    expected.append(", ");
                }
                expected.append("n").append(String.format("%03d", index));
            }
            expected.append("]]\n600\nn000\n");
            assertEquals(expected.toString(), result.output());
            // Union by size keeps the tree shallow even without compression.
            assertTrue(result.findSteps() <= 599L * 10L, "findSteps " + result.findSteps());
        });

        check("many sorted edges stress", () -> {
            StringBuilder script = new StringBuilder();
            for (int index = 0; index < 60; index++) {
                script.append("add v").append(index).append('\n');
            }
            int edges = 0;
            for (int left = 0; left < 60; left++) {
                for (int step = 1; step <= 4 && left + step < 60; step++) {
                    long weight = (left * 7 + step * 13) % 23;
                    script.append("edge v").append(left).append(" v").append(left + step)
                            .append(' ').append(weight).append('\n');
                    edges++;
                }
            }
            script.append("mst\n");
            RunResult result = runScript(script.toString());
            assertEquals((long) edges, result.edgesExamined());
            assertEquals(59L, result.edgesAccepted());
            assertFalse(result.output().contains("disconnected"), "connected graph");
        });

        check("unicode vertex names and edges", () -> {
            RunResult result = runScript("add 가\nadd \ue000\nadd 👋\nedge 👋 가 9\n"
                    + "edge 👋 \ue000 4\nedge 가 \ue000 6\nmst\ncomponents\ndump\n");
            assertEquals("[\ue000-👋(4), 가-\ue000(6)] = 10\n"
                    + "[[가], [\ue000], [👋]]\n"
                    + "가: parent=가, size=1, root=가\n"
                    + "\ue000: parent=\ue000, size=1, root=\ue000\n"
                    + "👋: parent=👋, size=1, root=👋\n", result.output());
        });
    }

    // -- source -------------------------------------------------------------

    private static void sourceChecks() {
        check("decode drops one bom", () ->
                assertEquals("add a\n", SourceReader.decode(
                        new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a', 'd', 'd',
                            ' ', 'a', '\n'}, "x")));

        check("decode keeps a second bom", () ->
                assertEquals("\ufeffadd", SourceReader.decode(
                        new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, (byte) 0xEF,
                            (byte) 0xBB, (byte) 0xBF, 'a', 'd', 'd'}, "x")));

        check("decode rejects invalid byte and reports offset", () -> {
            try {
                SourceReader.decode(new byte[] {'o', 'k', '\n', (byte) 0xFF}, "s.dsu");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s.dsu' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });

        check("decode rejects surrogate encoding", () -> {
            try {
                SourceReader.decode(new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80}, "x");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'x' is not valid UTF-8 (byte offset 0).", e.getMessage());
            }
        });

        check("split lines lf crlf cr", () -> {
            assertEquals(List.of("a", "b", "c"), SourceReader.splitLines("a\r\nb\rc\n"));
            assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb"));
            assertEquals(List.of(), SourceReader.splitLines(""));
            assertEquals(List.of(""), SourceReader.splitLines("\n"));
            assertEquals(List.of("a", "", "", "b"), SourceReader.splitLines("a\n\n\r\nb\n"));
        });
    }

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("blank and comment lines are skipped", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   ", 1));
            assertEquals(null, ScriptParser.parseLine("# comment", 1));
            assertEquals(null, ScriptParser.parseLine("  \t# comment", 1));
        });

        check("simple commands", () -> {
            Op op = ScriptParser.parseLine("add a", 1);
            assertEquals("add", op.kind());
            assertEquals(List.of("a"), op.args());
            assertEquals(1, op.line());
            assertEquals(1, op.column());
            assertEquals(0L, op.weight());
            Op union = ScriptParser.parseLine("union a b", 2);
            assertEquals(List.of("a", "b"), union.args());
            Op same = ScriptParser.parseLine("same a b", 3);
            assertEquals("same", same.kind());
            assertEquals(List.of("a", "b"), same.args());
        });

        check("no argument commands", () -> {
            for (String name : new String[] {"components", "mst", "dump", "clear"}) {
                Op op = ScriptParser.parseLine(name, 5);
                assertEquals(name, op.kind());
                assertEquals(List.of(), op.args());
                assertEquals(5, op.line());
                assertEquals(1, op.column());
            }
        });

        check("tabs and spaces separate tokens", () -> {
            Op op = ScriptParser.parseLine("\t  union\t\ta \t b  ", 1);
            assertEquals("union", op.kind());
            assertEquals(List.of("a", "b"), op.args());
            assertEquals(4, op.column());
        });

        check("edge keeps names and weight", () -> {
            Op op = ScriptParser.parseLine("edge a b 42", 7);
            assertEquals("edge", op.kind());
            assertEquals(List.of("a", "b"), op.args());
            assertEquals(42L, op.weight());
            assertEquals(7, op.line());
            assertEquals(1, op.column());
        });

        check("edge weights at bounds", () -> {
            assertEquals(0L, ScriptParser.parseLine("edge a b 0", 1).weight());
            assertEquals(Long.MAX_VALUE,
                    ScriptParser.parseLine("edge a b 9223372036854775807", 1).weight());
            assertEquals(7L, ScriptParser.parseLine("edge a b 007", 1).weight());
        });

        check("invalid weights", () -> {
            for (String token : new String[] {"-1", "+1", "1.5", "1e3", "1_000", "abc"}) {
                String message = "invalid weight '" + token + "': expected a non-negative integer.";
                assertScriptError(() -> ScriptParser.parseLine("edge a b " + token, 1),
                        1, 10, message);
            }
            assertScriptError(() -> ScriptParser.parseLine("edge a b 9223372036854775808", 1),
                    1, 10, "invalid weight '9223372036854775808': exceeds 9223372036854775807.");
        });

        check("unknown command", () ->
                assertScriptError(() -> ScriptParser.parseLine("connect a b", 2),
                        2, 1, "unknown command 'connect'."));

        check("unknown command column after spaces", () ->
                assertScriptError(() -> ScriptParser.parseLine("   bogus", 1),
                        1, 4, "unknown command 'bogus'."));

        check("unknown unicode command", () ->
                assertScriptError(() -> ScriptParser.parseLine("  합치기 a b", 1),
                        1, 3, "unknown command '합치기'."));

        check("missing arguments", () -> {
            assertScriptError(() -> ScriptParser.parseLine("  add", 3),
                    3, 6, "add requires an argument.");
            assertScriptError(() -> ScriptParser.parseLine("  find", 3),
                    3, 7, "find requires an argument.");
            assertScriptError(() -> ScriptParser.parseLine("  size", 3),
                    3, 7, "size requires an argument.");
            assertScriptError(() -> ScriptParser.parseLine("  union a", 3),
                    3, 8, "union requires 2 arguments.");
            assertScriptError(() -> ScriptParser.parseLine("  same", 3),
                    3, 7, "same requires 2 arguments.");
            assertScriptError(() -> ScriptParser.parseLine("  edge a b", 3),
                    3, 7, "edge requires 3 arguments.");
        });

        check("unexpected argument", () -> {
            assertScriptError(() -> ScriptParser.parseLine("add a b", 1),
                    1, 7, "unexpected argument 'b'.");
            assertScriptError(() -> ScriptParser.parseLine("mst extra", 1),
                    1, 5, "unexpected argument 'extra'.");
        });

        check("unexpected argument column counts code points", () ->
                assertScriptError(() -> ScriptParser.parseLine("add 👋 가 나", 1),
                        1, 7, "unexpected argument '가'."));

        check("weight error column counts code points", () ->
                assertScriptError(() -> ScriptParser.parseLine("  edge 👋 가 -3", 1),
                        1, 12, "invalid weight '-3': expected a non-negative integer."));

        check("hash inside a token is kept", () -> {
            assertEquals(List.of("a#b"), ScriptParser.parseLine("add a#b", 1).args());
            assertEquals(List.of("#a"), ScriptParser.parseLine("add #a", 1).args());
        });

        check("nul and unicode names are tokens", () -> {
            Op op = ScriptParser.parseLine("union a\u0000b 가👋", 1);
            assertEquals(List.of("a\u0000b", "가👋"), op.args());
        });

        check("command is case sensitive", () ->
                assertScriptError(() -> ScriptParser.parseLine("ADD a", 1),
                        1, 1, "unknown command 'ADD'."));

        check("first error stops the parse", () ->
                assertScriptError(() -> parse("add a\nbogus\nadd b\nedge a b x\n"),
                        2, 1, "unknown command 'bogus'."));

        check("empty script parses to no operations", () -> assertEquals(0, parse("").size()));

        check("line numbers follow blank and comment lines", () -> {
            List<Op> ops = parse("# header\n\nadd a\n  add b  \nunion a b\n");
            assertEquals(3, ops.size());
            assertEquals(3, ops.get(0).line());
            assertEquals(4, ops.get(1).line());
            assertEquals(5, ops.get(2).line());
        });
    }

    // -- engine and formats -------------------------------------------------

    private static void engineChecks() {
        check("empty script result", () -> {
            RunResult result = runScript("");
            assertEquals("", result.output());
            assertEquals(0, result.vertices());
            assertEquals(0L, result.operations());
            assertEquals(null, result.lastMstWeight());
        });

        check("add and counters", () -> {
            RunResult result = runScript("add a\nadd b\nadd c\n");
            assertEquals("", result.output());
            assertEquals(3, result.vertices());
            assertEquals(3, result.peakVertices());
            assertEquals(3, result.componentCount());
            assertEquals(3L, result.operations());
            assertEquals(3L, result.adds());
        });

        check("output lines in order", () -> {
            RunResult result = runScript("add a\nadd b\nadd c\nfind a\nunion a b\nsame a b\n"
                    + "same a c\nsize b\ncomponents\n");
            assertEquals("a\ntrue\nfalse\n2\n[[a, b], [c]]\n", result.output());
            assertEquals(1L, result.unions());
            assertEquals(0L, result.noops());
            assertEquals(2, result.componentCount());
        });

        check("peak vertices across clear", () -> {
            RunResult result = runScript("add a\nadd b\nclear\nadd c\nadd d\nadd e\nclear\n");
            assertEquals(0, result.vertices());
            assertEquals(3, result.peakVertices());
            assertEquals(7L, result.operations());
            assertEquals(5L, result.adds());
            assertEquals(0, result.componentCount());
        });

        check("mst line and counters", () -> {
            RunResult result = runScript("add a\nadd b\nadd c\nedge a b 1\nedge b c 2\n"
                    + "edge a c 3\nmst\n");
            assertEquals("[a-b(1), b-c(2)] = 3\n", result.output());
            assertEquals(3, result.edges());
            assertEquals(1L, result.mstRuns());
            assertEquals(1L, result.sorts());
            assertEquals(3L, result.edgesExamined());
            assertEquals(2L, result.edgesAccepted());
            assertEquals(3L, result.lastMstWeight());
        });

        check("mst disconnected line", () -> {
            RunResult result = runScript("add a\nadd b\nadd c\nedge a b 4\nmst\n");
            assertEquals("[a-b(4)] = 4 (disconnected: 2 components)\n", result.output());
        });

        check("dump lines follow index order", () -> {
            RunResult result = runScript("add z\nadd a\nunion z a\ndump\n");
            assertEquals(List.of("z: parent=z, size=2, root=z", "a: parent=z, size=2, root=z"),
                    Arrays.asList(result.output().split("\n", -1)).subList(0, 2));
        });

        check("clear keeps cumulative counters", () -> {
            RunResult result = runScript("add a\nadd b\nunion a b\nedge a b 2\nmst\nclear\nmst\n");
            assertEquals(2L, result.mstRuns());
            assertEquals(1L, result.unions());
            assertEquals(0, result.edges());
            assertEquals("[a-b(2)] = 2\n[] = 0\n", result.output());
            assertEquals(0L, result.lastMstWeight());
        });

        check("runtime error positions", () -> {
            assertScriptError(() -> runScript("add a\nadd a\n"),
                    2, 1, "vertex 'a' already exists.");
            assertScriptError(() -> runScript("  find z\n"),
                    1, 3, "vertex 'z' does not exist.");
            assertScriptError(() -> runScript("add a\nadd b\n  union a q\n"),
                    3, 3, "vertex 'q' does not exist.");
            assertScriptError(() -> runScript("add a\n   edge a a 1\n"),
                    2, 4, "self-loop on 'a' is not allowed.");
        });

        check("overflow error at the mst command", () ->
                assertScriptError(() -> runScript("add a\nadd b\n"
                        + "edge a b 9223372036854775807\nadd c\nedge b c 1\n  mst\n"),
                        6, 3, "total weight overflow on edge 'a-b'."));

        check("syntax error beats an earlier runtime error", () ->
                assertScriptError(() -> runScript("find nobody\nadd a b\n"),
                        2, 7, "unexpected argument 'b'."));

        check("unicode names round trip", () -> {
            RunResult result = runScript("add 가\nadd \ue000\nadd 👋\nunion 👋 가\n"
                    + "components\nsize 가\nfind 👋\n");
            assertEquals(List.of("[[가, 👋], [\ue000]]", "2", "가"),
                    Arrays.asList(result.output().split("\n", -1)).subList(0, 3));
        });

        check("comments and blanks do not count as operations", () -> {
            RunResult result = runScript("# comment\n\n   \nadd a\n# done\n");
            assertEquals(1L, result.operations());
            assertEquals(1L, result.adds());
        });
    }

    private static void formatChecks() {
        check("format components", () -> {
            assertEquals("[]", Engine.formatComponents(List.of()));
            assertEquals("[[a, b], [c]]",
                    Engine.formatComponents(List.of(List.of("a", "b"), List.of("c"))));
            assertEquals("[[가, 👋]]", Engine.formatComponents(List.of(List.of("가", "👋"))));
        });
    }

    // -- reports ------------------------------------------------------------

    private static RunResult sampleResult(Long lastMstWeight) {
        return new RunResult(3, 4, 2, 1, 9L, 3L, 1L, 1L, 6L, 4L, 1L, 1L, 1L, 2L, 2L, 2L,
                lastMstWeight, "a\n");
    }

    private static void reportChecks() {
        check("stats rows and padding", () -> {
            String text = Report.renderStats(sampleResult(7L));
            String[] lines = text.split("\n", -1);
            assertEquals(18, lines.length);
            assertEquals(20, Report.KEY_WIDTH);
            assertEquals("vertices              3", lines[0]);
            assertEquals("peakVertices          4", lines[1]);
            assertEquals("edges                 2", lines[2]);
            assertEquals("componentCount        1", lines[3]);
            assertEquals("operations            9", lines[4]);
            assertEquals("adds                  3", lines[5]);
            assertEquals("unions                1", lines[6]);
            assertEquals("noops                 1", lines[7]);
            assertEquals("finds                 6", lines[8]);
            assertEquals("findSteps             4", lines[9]);
            assertEquals("pathCompressions      1", lines[10]);
            assertEquals("mstRuns               1", lines[11]);
            assertEquals("sorts                 1", lines[12]);
            assertEquals("comparisons           2", lines[13]);
            assertEquals("edgesExamined         2", lines[14]);
            assertEquals("edgesAccepted         2", lines[15]);
            assertEquals("lastMstWeight         7", lines[16]);
            assertEquals("", lines[17]);
        });

        check("stats dash when no mst has run", () ->
                assertEquals("lastMstWeight         -",
                        Report.renderStats(sampleResult(null)).split("\n", -1)[16]));

        check("stats keys in order", () -> {
            String[] lines = Report.renderStats(sampleResult(7L)).split("\n", -1);
            String[] keys = new String[17];
            for (int index = 0; index < 17; index++) {
                keys[index] = lines[index].substring(0, 20).trim();
            }
            assertEquals(List.of("vertices", "peakVertices", "edges", "componentCount",
                    "operations", "adds", "unions", "noops", "finds", "findSteps",
                    "pathCompressions", "mstRuns", "sorts", "comparisons", "edgesExamined",
                    "edgesAccepted", "lastMstWeight"), Arrays.asList(keys));
        });
    }

    private static void jsonChecks() {
        check("json quote escapes", () -> {
            assertEquals("\"abc\"", Report.jsonQuote("abc"));
            assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c"));
            assertEquals("\"a\\nb\\rc\\td\"", Report.jsonQuote("a\nb\rc\td"));
            assertEquals("\"\\b\\f\"", Report.jsonQuote("\b\f"));
            assertEquals("\"\\u0000\\u001f\"", Report.jsonQuote("\u0000\u001f"));
            assertEquals("\"가👋\"", Report.jsonQuote("가👋"));
        });

        check("json report fields and values", () -> {
            String text = Report.renderJson(sampleResult(7L));
            assertTrue(text.endsWith("}\n"), "ends with newline");
            String[] lines = text.split("\n", -1);
            assertEquals("  \"vertices\": 3,", lines[1]);
            assertEquals("  \"peakVertices\": 4,", lines[2]);
            assertEquals("  \"edges\": 2,", lines[3]);
            assertEquals("  \"componentCount\": 1,", lines[4]);
            assertEquals("  \"operations\": 9,", lines[5]);
            assertEquals("  \"finds\": 6,", lines[9]);
            assertEquals("  \"pathCompressions\": 1,", lines[11]);
            assertEquals("  \"comparisons\": 2,", lines[14]);
            assertEquals("  \"edgesExamined\": 2,", lines[15]);
            assertEquals("  \"edgesAccepted\": 2,", lines[16]);
            assertEquals("  \"lastMstWeight\": 7", lines[17]);
            assertEquals(20, lines.length);
        });

        check("json null last weight", () -> {
            String text = Report.renderJson(sampleResult(null));
            assertTrue(text.contains("  \"lastMstWeight\": null\n"), "null weight");
        });
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "no json by default");
            assertFalse(options.asStats(), "no stats by default");
            assertFalse(options.wantHelp(), "no help by default");
        });

        check("parse flags", () -> {
            assertTrue(Cli.parseArgs(new String[] {"--json"}).asJson(), "json flag");
            assertTrue(Cli.parseArgs(new String[] {"--stats"}).asStats(), "stats flag");
            Cli.Options options = Cli.parseArgs(new String[] {"script.dsu", "--stats"});
            assertEquals("script.dsu", options.file());
            assertTrue(options.asStats(), "stats after file");
            Cli.Options afterDashDash = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", afterDashDash.file());
            assertFalse(afterDashDash.asStats(), "no stats after --");
        });

        check("help skips validation", () ->
                assertTrue(Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp(), "help wins"));

        check("unknown option raises even with help", () -> {
            try {
                Cli.parseArgs(new String[] {"--help", "--bogus"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '--bogus'.", e.getMessage());
            }
        });

        check("too many files", () -> {
            try {
                Cli.parseArgs(new String[] {"a.dsu", "b.dsu"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("expected at most one input file, got 2.", e.getMessage());
            }
        });

        check("json and stats conflict", () -> {
            try {
                Cli.parseArgs(new String[] {"--json", "--stats"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("options '--json' and '--stats' cannot be used together.",
                        e.getMessage());
            }
        });
    }

    private static void cliRunChecks() {
        check("help exits zero", () -> {
            CliResult result = cli("--help");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });

        check("short help exits zero", () -> {
            CliResult result = cli("-h");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
        });

        check("usage error message", () -> {
            CliResult result = cli("--nope");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'dsuops --help' for more information.\n", result.err());
        });

        check("json stats conflict exits two", () -> {
            CliResult result = cli("--json", "--stats");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("cannot be used together"), "conflict message");
        });

        check("stdin script", () -> {
            CliResult result = cli(new String[0], "add a\nadd b\nunion a b\nsame a b\nfind b\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("true\na\n", result.out());
            assertEquals("", result.err());
        });

        check("stdin with dash", () -> {
            CliResult result = cli(new String[] {"-"}, "add a\ncomponents\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[[a]]\n", result.out());
        });

        check("file input", () -> {
            Path path = write("script.dsu", "add a\nadd b\nedge a b 3\nmst\n"
                    .getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a-b(3)] = 3\n", result.out());
            assertEquals("", result.err());
        });

        check("stats and json from stdin", () -> {
            byte[] script = "add a\nadd b\nedge a b 3\nmst\n".getBytes(StandardCharsets.UTF_8);
            CliResult stats = cli(new String[] {"--stats"}, script);
            assertEquals(Cli.EXIT_OK, stats.status());
            assertTrue(stats.out().contains("lastMstWeight         3\n"), "stats weight");
            CliResult json = cli(new String[] {"--json"}, script);
            assertEquals(Cli.EXIT_OK, json.status());
            assertTrue(json.out().contains("\"lastMstWeight\": 3\n"), "json weight");
        });

        check("bom crlf script", () -> {
            byte[] script = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a', 'd', 'd', ' ', 'a',
                '\r', '\n', 'a', 'd', 'd', ' ', 'b', '\r', '\n', 'u', 'n', 'i', 'o', 'n',
                ' ', 'a', ' ', 'b', '\r', '\n', 'c', 'o', 'm', 'p', 'o', 'n', 'e', 'n',
                't', 's', '\r', '\n'};
            CliResult result = cli(new String[0], script);
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[[a, b]]\n", result.out());
        });

        check("script error names stdin and position", () -> {
            CliResult result = cli(new String[0], "add a\n  add a\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 3: vertex 'a' already exists.\n",
                    result.err());
        });

        check("script error names file", () -> {
            Path path = write("broken.dsu", "add a\nedge a a 1\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: " + path + ": line 2, column 1: self-loop on 'a' is not allowed.\n",
                    result.err());
        });

        check("failed run prints no partial stdout", () -> {
            CliResult result = cli(new String[0], "add a\nadd b\ncomponents\nfind missing\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("vertex 'missing' does not exist."), "message");
        });

        check("syntax error beats runtime error", () -> {
            CliResult result = cli(new String[0], "find missing\nadd a b\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("line 2, column 7: unexpected argument 'b'."),
                    "syntax error message");
        });

        check("unicode script", () -> {
            CliResult result = cli(new String[0], "add 안녕\nadd 👋\nedge 안녕 👋 5\nmst\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[안녕-👋(5)] = 5\n", result.out());
        });
    }

    private static void cliInputChecks() {
        check("missing file exits three", () -> {
            CliResult result = cli("no-such-file.dsu");
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: cannot read 'no-such-file.dsu': No such file or directory\n",
                    result.err());
        });

        check("directory exits three", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    "directory error message");
        });

        check("invalid UTF-8 exits three", () -> {
            byte[] data = "add a\n".getBytes(StandardCharsets.UTF_8);
            byte[] broken = Arrays.copyOf(data, data.length + 2);
            broken[data.length] = (byte) 0xFF;
            broken[data.length + 1] = '\n';
            Path path = write("bad-utf8.dsu", broken);
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 6).\n",
                    result.err());
        });
    }

    private static void reportResults() {
        System.out.println(passed + " checks passed");
        if (!failures.isEmpty()) {
            System.out.println(failures.size() + " checks failed:");
            for (String failure : failures) {
                System.out.println("  FAIL: " + failure);
            }
            System.exit(1);
        }
    }
}
