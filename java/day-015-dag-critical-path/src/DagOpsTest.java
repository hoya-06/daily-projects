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
 * Day 15 — tests for the binary min-heap, the DAG, Kahn's algorithm, the
 * forward/backward DP passes, the critical path, source decoding, script
 * parsing, the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out DagOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class DagOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private DagOpsTest() {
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
        tempDir = Files.createTempDirectory("dagops-test-");
        heapChecks();
        graphStateChecks();
        toposortChecks();
        scheduleChecks();
        criticalPathChecks();
        dumpAndClearChecks();
        randomizedChecks();
        stressChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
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

    private static void assertDagError(Check body, String expectedMessage) {
        try {
            body.run();
        } catch (DagException e) {
            if (!expectedMessage.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected DagException but got " + thrown);
        }
        throw new AssertionError("expected DagException to be thrown");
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

    private static DagGraph graph(String[] vertices, Object[][] edges) {
        DagGraph graph = new DagGraph();
        for (String name : vertices) {
            graph.addVertex(name);
        }
        for (Object[] edge : edges) {
            graph.addEdge((String) edge[0], (String) edge[1], ((Number) edge[2]).longValue());
        }
        return graph;
    }

    private static DagGraph withVertices(String... names) {
        DagGraph graph = new DagGraph();
        for (String name : names) {
            graph.addVertex(name);
        }
        return graph;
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

    // -- heap ----------------------------------------------------------------

    private static void heapChecks() {
        check("heap starts empty", () -> {
            DagGraph.MinHeap heap = new DagGraph.MinHeap();
            assertTrue(heap.isEmpty(), "empty");
            assertEquals(0L, heap.pushes);
            assertEquals(0L, heap.pops);
            assertEquals(0L, heap.comparisons);
        });

        check("heap push and pop order", () -> {
            DagGraph.MinHeap heap = new DagGraph.MinHeap();
            for (int value : new int[] {5, 1, 3, 0, 9, 2}) {
                heap.push(value);
            }
            List<Integer> popped = new ArrayList<>();
            while (!heap.isEmpty()) {
                popped.add(heap.pop());
            }
            assertEquals(List.of(0, 1, 2, 3, 5, 9), popped);
            assertEquals(6L, heap.pushes);
            assertEquals(6L, heap.pops);
        });

        check("heap comparison counts", () -> {
            DagGraph.MinHeap heap = new DagGraph.MinHeap();
            heap.push(3);
            assertEquals(0L, heap.comparisons);
            heap.push(1);
            assertEquals(1L, heap.comparisons);
            heap.push(2);
            assertEquals(2L, heap.comparisons);
            assertEquals(List.of(1, 3, 2), heap.items);
            assertEquals(1, heap.pop());
            assertEquals(3L, heap.comparisons);
            assertEquals(2, heap.pop());
            assertEquals(3L, heap.comparisons);
            assertEquals(3, heap.pop());
            assertEquals(3L, heap.pops);
        });

        check("heap sift-down chooses smallest child", () -> {
            DagGraph.MinHeap heap = new DagGraph.MinHeap();
            for (int value : new int[] {0, 7, 3, 9, 8}) {
                heap.push(value);
            }
            assertEquals(0, heap.pop());
            assertEquals(3, heap.items.get(0));
            assertEquals(3, heap.pop());
            assertEquals(7, heap.pop());
            assertEquals(8, heap.pop());
            assertEquals(9, heap.pop());
        });

        check("heap pop with no right child", () -> {
            DagGraph.MinHeap heap = new DagGraph.MinHeap();
            for (int value : new int[] {0, 5, 2}) {
                heap.push(value);
            }
            assertEquals(0, heap.pop());
            assertEquals(List.of(2, 5), heap.items);
            assertEquals(3L, heap.comparisons);
        });
    }

    // -- graph state ----------------------------------------------------------

    private static void graphStateChecks() {
        check("empty graph state", () -> {
            DagGraph graph = new DagGraph();
            assertEquals(0, graph.vertexCount());
            assertEquals(0, graph.edgeCount());
            assertTrue(graph.queryEmpty(), "empty");
            assertEquals(null, graph.lastDuration());
            assertEquals(null, graph.lastOrder());
            assertEquals(null, graph.lastCriticalPath());
            assertEquals(0L, graph.adds());
            assertEquals(0L, graph.topoRuns());
            assertEquals(0L, graph.scheduleRuns());
            assertEquals(0L, graph.criticalRuns());
            assertEquals(0L, graph.heapPushes());
            assertEquals(0L, graph.heapPops());
            assertEquals(0L, graph.comparisons());
            assertEquals(0L, graph.edgesExamined());
            assertEquals(List.of(), graph.dumpLines());
        });

        check("vertices kept in code-point order", () -> {
            DagGraph graph = withVertices("z", "a", "m");
            assertEquals(List.of("a", "m", "z"), List.of(
                    graph.dumpLines().get(0).split(":")[0],
                    graph.dumpLines().get(1).split(":")[0],
                    graph.dumpLines().get(2).split(":")[0]));
            assertEquals(3L, graph.adds());
        });

        check("unicode ordering puts U+E000 below an emoji", () -> {
            DagGraph graph = withVertices("\uD83D\uDC4B", "\uE000", "a");
            assertEquals("[a, \ue000, \uD83D\uDC4B]", graph.toposort());
        });

        check("duplicate vertex rejected", () -> {
            DagGraph graph = withVertices("a");
            assertDagError(() -> graph.addVertex("a"), "vertex 'a' already exists.");
            assertEquals(1, graph.vertexCount());
        });

        check("addEdge requires existing endpoints", () -> {
            DagGraph graph = withVertices("a");
            assertDagError(() -> graph.addEdge("x", "y", 1L), "vertex 'x' does not exist.");
            assertDagError(() -> graph.addEdge("a", "y", 1L), "vertex 'y' does not exist.");
            assertDagError(() -> graph.addEdge("b", "a", 1L), "vertex 'b' does not exist.");
            assertEquals(0, graph.edgeCount());
            assertEquals(1L, graph.adds());
        });

        check("self-loop rejected after existence", () -> {
            DagGraph graph = withVertices("a");
            assertDagError(() -> graph.addEdge("a", "a", 1L), "self-loop on 'a' is not allowed.");
            assertDagError(() -> graph.addEdge("q", "q", 1L), "vertex 'q' does not exist.");
        });

        check("parallel edges kept in insertion order", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {
                    {"a", "b", 5L}, {"a", "b", 2L}, {"a", "b", 0L}});
            assertEquals(3, graph.edgeCount());
            assertEquals(5L, graph.adds());
            assertEquals(List.of("a: [b(5), b(2), b(0)]", "b: []"), graph.dumpLines());
        });

        check("nul inside a vertex name", () -> {
            DagGraph graph = withVertices("a\u0000b");
            assertEquals(List.of("a\u0000b: []"), graph.dumpLines());
            assertDagError(() -> graph.addVertex("a\u0000b"), "vertex 'a\u0000b' already exists.");
        });

        check("queries count vertices, edges and emptiness", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {{"a", "c", 3L}, {"b", "c", 0L}});
            assertEquals(3, graph.queryVertices());
            assertEquals(2, graph.queryEdges());
            assertFalse(graph.queryEmpty(), "not empty");
            assertEquals(List.of("a: [c(3)]", "b: [c(0)]", "c: []"), graph.dumpLines());
        });
    }

    // -- toposort -------------------------------------------------------------

    private static void toposortChecks() {
        check("toposort empty graph", () -> {
            DagGraph graph = new DagGraph();
            assertEquals("[]", graph.toposort());
            assertEquals(List.of(), graph.lastOrder());
            assertEquals(1L, graph.topoRuns());
            assertEquals(0L, graph.heapPushes());
            assertEquals(0L, graph.comparisons());
        });

        check("toposort single vertex", () -> {
            DagGraph graph = withVertices("a");
            assertEquals("[a]", graph.toposort());
            assertEquals(1L, graph.heapPushes());
            assertEquals(1L, graph.heapPops());
            assertEquals(0L, graph.comparisons());
        });

        check("toposort chain added backwards", () -> {
            DagGraph graph = graph(new String[] {"d", "c", "b", "a"}, new Object[][] {
                    {"c", "d", 1L}, {"b", "c", 1L}, {"a", "b", 1L}});
            assertEquals("[a, b, c, d]", graph.toposort());
        });

        check("toposort diamond picks smallest ready", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 1L}, {"a", "c", 1L}, {"b", "d", 1L}, {"c", "d", 1L}});
            assertEquals("[a, b, c, d]", graph.toposort());
            assertEquals(4L, graph.heapPushes());
            assertEquals(4L, graph.heapPops());
            assertEquals(1L, graph.comparisons());
            assertEquals(8L, graph.edgesExamined());
        });

        check("toposort tie-break is code-point order", () -> {
            DagGraph graph = withVertices("z", "m", "a");
            assertEquals("[a, m, z]", graph.toposort());
        });

        check("toposort heap over many ready vertices", () -> {
            DagGraph graph = graph(
                    new String[] {"a", "b", "c", "d", "e", "f"},
                    new Object[][] {{"a", "f", 1L}, {"a", "d", 1L}, {"b", "e", 1L}, {"b", "c", 1L}});
            assertEquals("[a, b, c, d, e, f]", graph.toposort());
        });

        check("toposort parallel edges count in in-degree", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", 1L}, {"a", "b", 2L}, {"b", "c", 3L}});
            assertEquals("[a, b, c]", graph.toposort());
        });

        check("toposort two vertex cycle", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {
                    {"a", "b", 1L}, {"b", "a", 1L}});
            assertDagError(graph::toposort, "cycle detected: [a, b].");
            assertEquals(1L, graph.topoRuns());
        });

        check("toposort cycle with tail and downstream", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 1L}, {"b", "c", 1L}, {"c", "b", 1L}, {"c", "d", 1L}});
            assertDagError(graph::toposort, "cycle detected: [b, c, d].");
        });

        check("toposort four vertex cycle", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 1L}, {"b", "c", 1L}, {"c", "d", 1L}, {"d", "a", 1L}});
            assertDagError(graph::toposort, "cycle detected: [a, b, c, d].");
        });

        check("cycle keeps the previous lastOrder", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {{"a", "b", 1L}});
            graph.toposort();
            graph.addEdge("b", "a", 1L);
            assertDagError(graph::toposort, "cycle detected: [a, b].");
            assertEquals(List.of("a", "b"), graph.lastOrder());
        });

        check("toposort does not touch duration or critical path", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {{"a", "b", 3L}});
            graph.toposort();
            assertEquals(null, graph.lastDuration());
            assertEquals(null, graph.lastCriticalPath());
            assertEquals(List.of("a", "b"), graph.lastOrder());
        });
    }

    // -- schedule -------------------------------------------------------------

    private static void scheduleChecks() {
        check("schedule empty graph", () -> {
            DagGraph graph = new DagGraph();
            assertEquals(List.of(), graph.schedule());
            assertEquals(0L, graph.lastDuration());
            assertEquals(List.of(), graph.lastOrder());
            assertEquals(1L, graph.scheduleRuns());
        });

        check("schedule single vertex", () -> {
            DagGraph graph = withVertices("a");
            assertEquals(List.of("a: earliest=0, latest=0, slack=0"), graph.schedule());
            assertEquals(0L, graph.lastDuration());
        });

        check("schedule project diamond", () -> {
            DagGraph graph = graph(
                    new String[] {"plan", "design", "backend", "frontend", "test"},
                    new Object[][] {{"plan", "design", 3L}, {"design", "backend", 5L},
                            {"design", "frontend", 4L}, {"backend", "test", 4L},
                            {"frontend", "test", 3L}});
            assertEquals(List.of(
                    "plan: earliest=0, latest=0, slack=0",
                    "design: earliest=3, latest=3, slack=0",
                    "backend: earliest=8, latest=8, slack=0",
                    "frontend: earliest=7, latest=9, slack=2",
                    "test: earliest=12, latest=12, slack=0"), graph.schedule());
            assertEquals(12L, graph.lastDuration());
        });

        check("schedule disconnected components share the duration", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"},
                    new Object[][] {{"a", "b", 5L}, {"c", "d", 2L}});
            assertEquals(List.of(
                    "a: earliest=0, latest=0, slack=0",
                    "b: earliest=5, latest=5, slack=0",
                    "c: earliest=0, latest=3, slack=3",
                    "d: earliest=2, latest=5, slack=3"), graph.schedule());
            assertEquals(5L, graph.lastDuration());
        });

        check("schedule zero weights", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 0L}, {"a", "c", 0L}, {"b", "d", 0L}, {"c", "d", 0L}});
            assertEquals(List.of(
                    "a: earliest=0, latest=0, slack=0",
                    "b: earliest=0, latest=0, slack=0",
                    "c: earliest=0, latest=0, slack=0",
                    "d: earliest=0, latest=0, slack=0"), graph.schedule());
            assertEquals(0L, graph.lastDuration());
        });

        check("schedule parallel edges take the maximum", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {
                    {"a", "b", 3L}, {"a", "b", 7L}, {"a", "b", 5L}});
            assertEquals(List.of("a: earliest=0, latest=0, slack=0",
                    "b: earliest=7, latest=7, slack=0"), graph.schedule());
            assertEquals(7L, graph.lastDuration());
        });

        check("schedule cycle is an error", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {
                    {"a", "b", 1L}, {"b", "a", 1L}});
            assertDagError(graph::schedule, "cycle detected: [a, b].");
            assertEquals(1L, graph.scheduleRuns());
            assertEquals(null, graph.lastDuration());
        });

        check("schedule maximum weight boundary", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {
                    {"a", "b", DagGraph.MAX_WEIGHT}});
            assertEquals(List.of("a: earliest=0, latest=0, slack=0",
                    "b: earliest=9223372036854775807, latest=9223372036854775807, slack=0"),
                    graph.schedule());
            assertEquals(Long.valueOf(DagGraph.MAX_WEIGHT), graph.lastDuration());
        });

        check("schedule overflow message", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", DagGraph.MAX_WEIGHT}, {"b", "c", 1L}});
            assertEquals("[a, b, c]", graph.toposort());
            assertDagError(graph::schedule, "earliest time overflow on edge 'b' -> 'c'.");
            assertEquals(null, graph.lastDuration());
        });

        check("schedule zero plus maximum is fine", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", 0L}, {"b", "c", DagGraph.MAX_WEIGHT}});
            graph.schedule();
            assertEquals(Long.valueOf(DagGraph.MAX_WEIGHT), graph.lastDuration());
        });

        check("schedule Kahn does not count topoRuns", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {{"a", "b", 1L}});
            graph.schedule();
            assertEquals(0L, graph.topoRuns());
            assertEquals(1L, graph.scheduleRuns());
            assertEquals(0L, graph.criticalRuns());
            assertEquals(2L, graph.heapPushes());
            assertEquals(2L, graph.heapPops());
            assertEquals(4L, graph.edgesExamined());
        });

        check("schedule overflow in parallel edge", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", DagGraph.MAX_WEIGHT}, {"a", "b", 1L}, {"a", "c", 2L}, {"b", "c", 1L}});
            assertDagError(graph::schedule, "earliest time overflow on edge 'b' -> 'c'.");
        });
    }

    // -- critical path --------------------------------------------------------

    private static void criticalPathChecks() {
        check("criticalPath empty graph", () -> {
            DagGraph graph = new DagGraph();
            assertEquals("[] = 0", graph.criticalPath());
            assertEquals(Long.valueOf(0L), graph.lastDuration());
            assertEquals(List.of(), graph.lastCriticalPath());
            assertEquals(1L, graph.criticalRuns());
        });

        check("criticalPath single vertex", () -> {
            DagGraph graph = withVertices("a");
            assertEquals("[a] = 0", graph.criticalPath());
            assertEquals(List.of("a"), graph.lastCriticalPath());
        });

        check("criticalPath chain", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", 2L}, {"b", "c", 3L}});
            assertEquals("[a, b, c] = 5", graph.criticalPath());
            assertEquals(List.of("a", "b", "c"), graph.lastCriticalPath());
        });

        check("criticalPath lexicographic tie", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 2L}, {"a", "c", 2L}, {"b", "d", 2L}, {"c", "d", 2L}});
            assertEquals("[a, b, d] = 4", graph.criticalPath());
        });

        check("criticalPath tie by name not insertion order", () -> {
            DagGraph graph = graph(new String[] {"z", "y", "b", "a"}, new Object[][] {
                    {"b", "y", 5L}, {"a", "z", 5L}});
            assertEquals("[a, z] = 5", graph.criticalPath());
        });

        check("criticalPath skips disconnected component", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 5L}, {"c", "d", 2L}});
            assertEquals("[a, b] = 5", graph.criticalPath());
        });

        check("criticalPath prefers longer zero-weight path", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", 0L}, {"b", "c", 0L}, {"a", "c", 0L}});
            assertEquals("[a, b, c] = 0", graph.criticalPath());
        });

        check("criticalPath zero-weight detour tie", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 0L}, {"a", "c", 0L}, {"b", "d", 5L}, {"c", "d", 5L}});
            assertEquals("[a, b, d] = 5", graph.criticalPath());
        });

        check("criticalPath skips non-critical shortcut", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 3L}, {"b", "d", 4L}, {"a", "c", 1L}, {"c", "d", 1L}});
            assertEquals("[a, b, d] = 7", graph.criticalPath());
        });

        check("criticalPath skips smaller non-critical successor", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c", "d"}, new Object[][] {
                    {"a", "b", 1L}, {"b", "d", 1L}, {"a", "c", 3L}, {"c", "d", 3L}});
            assertEquals("[a, c, d] = 6", graph.criticalPath());
        });

        check("criticalPath unicode names", () -> {
            DagGraph graph = graph(new String[] {"가", "나", "다"}, new Object[][] {
                    {"가", "나", 2L}, {"나", "다", 2L}, {"가", "다", 4L}});
            assertEquals("[가, 나, 다] = 4", graph.criticalPath());
        });

        check("criticalPath overflow message", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", DagGraph.MAX_WEIGHT}, {"b", "c", 1L}});
            assertDagError(graph::criticalPath, "earliest time overflow on edge 'b' -> 'c'.");
            assertEquals(1L, graph.criticalRuns());
            assertEquals(null, graph.lastCriticalPath());
        });

        check("criticalPath cycle is an error", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {
                    {"a", "b", 1L}, {"b", "a", 0L}});
            assertDagError(graph::criticalPath, "cycle detected: [a, b].");
        });

        check("criticalPath does not count topoRuns", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {{"a", "b", 1L}});
            graph.criticalPath();
            assertEquals(0L, graph.topoRuns());
            assertEquals(0L, graph.scheduleRuns());
            assertEquals(1L, graph.criticalRuns());
        });

        check("criticalPath skips zero-weight back edge to a non-critical vertex", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", 0L}, {"a", "c", 4L}, {"b", "c", 0L}});
            assertEquals(List.of(
                    "a: earliest=0, latest=0, slack=0",
                    "b: earliest=0, latest=4, slack=4",
                    "c: earliest=4, latest=4, slack=0"), graph.schedule());
            assertEquals("[a, c] = 4", graph.criticalPath());
        });

        check("criticalPath sets lastOrder and lastDuration", () -> {
            DagGraph graph = graph(new String[] {"b", "a", "c"}, new Object[][] {
                    {"b", "a", 2L}, {"a", "c", 3L}});
            assertEquals("[b, a, c] = 5", graph.criticalPath());
            assertEquals(Long.valueOf(5L), graph.lastDuration());
            assertEquals(List.of("b", "a", "c"), graph.lastOrder());
        });
    }

    // -- dump and clear -------------------------------------------------------

    private static void dumpAndClearChecks() {
        check("dump lists edges in code-point vertex order", () -> {
            DagGraph graph = graph(new String[] {"b", "a", "c"}, new Object[][] {
                    {"a", "c", 0L}, {"a", "b", DagGraph.MAX_WEIGHT}, {"b", "c", 5L}});
            assertEquals(List.of(
                    "a: [c(0), b(9223372036854775807)]",
                    "b: [c(5)]",
                    "c: []"), graph.dumpLines());
        });

        check("clear resets state and last results, keeps counters", () -> {
            DagGraph graph = graph(new String[] {"a", "b", "c"}, new Object[][] {
                    {"a", "b", 2L}, {"a", "c", 1L}});
            graph.toposort();
            graph.schedule();
            graph.criticalPath();
            graph.addEdge("a", "b", 1L);
            graph.clear();
            assertEquals(0, graph.vertexCount());
            assertEquals(0, graph.edgeCount());
            assertEquals(null, graph.lastDuration());
            assertEquals(null, graph.lastOrder());
            assertEquals(null, graph.lastCriticalPath());
            assertTrue(graph.queryEmpty(), "empty after clear");
            assertEquals(6L, graph.adds());
            assertEquals(1L, graph.topoRuns());
            assertEquals(1L, graph.scheduleRuns());
            assertEquals(1L, graph.criticalRuns());
            assertTrue(graph.comparisons() > 0, "comparisons kept");
            assertTrue(graph.edgesExamined() > 0, "edgesExamined kept");
        });

        check("reuse after clear", () -> {
            DagGraph graph = graph(new String[] {"a", "b"}, new Object[][] {{"a", "b", 2L}});
            graph.clear();
            graph.addVertex("x");
            graph.addVertex("y");
            graph.addEdge("x", "y", 4L);
            assertEquals("[x, y]", graph.toposort());
            assertEquals("[x, y] = 4", graph.criticalPath());
        });
    }

    // -- randomized -----------------------------------------------------------

    private static void randomizedChecks() {
        check("random DAGs satisfy the schedule invariants", () -> {
            Random random = new Random(15);
            for (int trial = 0; trial < 25; trial++) {
                int count = 1 + random.nextInt(30);
                DagGraph graph = new DagGraph();
                List<String> names = new ArrayList<>();
                for (int i = 0; i < count; i++) {
                    String name = String.format("v%02d", i);
                    names.add(name);
                }
                List<String> shuffled = new ArrayList<>(names);
                java.util.Collections.shuffle(shuffled, random);
                for (String name : shuffled) {
                    graph.addVertex(name);
                }
                List<Object[]> edges = new ArrayList<>();
                int edgeCount = random.nextInt(count * 3 + 1);
                for (int e = 0; e < edgeCount && count >= 2; e++) {
                    // vXX names sort in index order, so u < v keeps the graph acyclic.
                    int u = random.nextInt(count - 1);
                    int v = u + 1 + random.nextInt(count - 1 - u);
                    long weight = random.nextInt(20);
                    graph.addEdge(names.get(u), names.get(v), weight);
                    edges.add(new Object[] {names.get(u), names.get(v), weight});
                }
                // Deterministic Kahn reference picking the smallest ready name.
                List<String> ready = new ArrayList<>();
                int[] inDegree = new int[count];
                for (Object[] edge : edges) {
                    inDegree[names.indexOf(edge[1])]++;
                }
                for (int i = 0; i < count; i++) {
                    if (inDegree[i] == 0) {
                        ready.add(names.get(i));
                    }
                }
                List<String> expectedOrder = new ArrayList<>();
                java.util.Collections.sort(ready, KeyOrder::compare);
                while (!ready.isEmpty()) {
                    String current = ready.remove(0);
                    expectedOrder.add(current);
                    for (Object[] edge : edges) {
                        if (edge[0].equals(current)) {
                            int index = names.indexOf(edge[1]);
                            inDegree[index]--;
                            if (inDegree[index] == 0) {
                                ready.add(names.get(index));
                                java.util.Collections.sort(ready, KeyOrder::compare);
                            }
                        }
                    }
                }
                assertEquals("[" + String.join(", ", expectedOrder) + "]", graph.toposort());
                List<String> scheduleLines = graph.schedule();
                assertEquals(count, scheduleLines.size());
                for (int i = 0; i < count; i++) {
                    String name = expectedOrder.get(i);
                    long earliest = earliestOf(names, edges, name);
                    long latest = latestOf(names, edges, name, graph.lastDuration());
                    String expectedLine = name + ": earliest=" + earliest + ", latest=" + latest
                            + ", slack=" + (latest - earliest);
                    assertEquals(expectedLine, scheduleLines.get(i));
                }
                String critical = graph.criticalPath();
                assertTrue(critical.endsWith(" = " + graph.lastDuration()), "critical duration");
                List<String> path = new ArrayList<>(List.of(
                        critical.substring(1, critical.indexOf(']')).split(", ")));
                // Path weight equals the duration and every step follows an edge.
                long total = 0;
                for (int i = 0; i + 1 < path.size(); i++) {
                    long best = -1;
                    for (Object[] edge : edges) {
                        if (edge[0].equals(path.get(i)) && edge[1].equals(path.get(i + 1))) {
                            best = Math.max(best, ((Number) edge[2]).longValue());
                        }
                    }
                    assertTrue(best >= 0, "critical path edge exists");
                    total += best;
                }
                assertEquals(graph.lastDuration().longValue(), total);
            }
        });
    }

    private static long earliestOf(List<String> names, List<Object[]> edges, String target) {
        long best = 0;
        boolean changed = true;
        long[] values = new long[names.size()];
        while (changed) {
            changed = false;
            for (Object[] edge : edges) {
                int u = names.indexOf(edge[0]);
                int v = names.indexOf(edge[1]);
                long candidate = values[u] + ((Number) edge[2]).longValue();
                if (candidate > values[v]) {
                    values[v] = candidate;
                    changed = true;
                }
            }
        }
        return values[names.indexOf(target)];
    }

    private static long latestOf(List<String> names, List<Object[]> edges, String target, long duration) {
        long[] values = new long[names.size()];
        for (int i = 0; i < values.length; i++) {
            values[i] = duration;
        }
        for (int pass = 0; pass < names.size(); pass++) {
            for (Object[] edge : edges) {
                int u = names.indexOf(edge[0]);
                int v = names.indexOf(edge[1]);
                long candidate = values[v] - ((Number) edge[2]).longValue();
                if (candidate < values[u]) {
                    values[u] = candidate;
                }
            }
        }
        return values[names.indexOf(target)];
    }

    // -- stress ---------------------------------------------------------------

    private static void stressChecks() {
        check("300 vertex chain", () -> {
            StringBuilder script = new StringBuilder();
            for (int i = 299; i >= 0; i--) {
                script.append("addVertex c").append(i).append('\n');
            }
            for (int i = 0; i < 299; i++) {
                script.append("addEdge c").append(i).append(" c").append(i + 1).append(' ')
                        .append((i * 7) % 11).append('\n');
            }
            script.append("toposort\nschedule\ncriticalPath\n");
            RunResult result = runScript(script.toString());
            String[] lines = result.output().split("\n");
            assertEquals(302, lines.length);
            assertTrue(lines[0].startsWith("[c0, c1, c2, "), "toposort starts at c0");
            assertTrue(lines[301].startsWith("[c0, c1, c2, "), "critical path starts at c0");
            assertEquals(602L, result.operations());
        });

        check("200 vertices and 600 edges random DAG", () -> {
            Random random = new Random(150);
            StringBuilder script = new StringBuilder();
            for (int i = 0; i < 200; i++) {
                script.append("addVertex v").append(String.format("%03d", i)).append('\n');
            }
            int edges = 0;
            for (int e = 0; e < 600; e++) {
                int u = random.nextInt(199);
                int v = u + 1 + random.nextInt(199 - u);
                script.append("addEdge v").append(String.format("%03d", u)).append(" v")
                        .append(String.format("%03d", v)).append(' ').append(random.nextInt(100))
                        .append('\n');
                edges++;
            }
            script.append("toposort\nschedule\ncriticalPath\n");
            RunResult result = runScript(script.toString());
            assertEquals(200, result.vertices());
            assertEquals(edges, result.edges());
            assertEquals(1L, result.topoRuns());
            assertEquals(1L, result.scheduleRuns());
            assertEquals(1L, result.criticalRuns());
            assertTrue(result.heapPushes() > 0 && result.heapPushes() == result.heapPops(),
                    "heap pushes match pops");
            assertTrue(result.edgesExamined() >= 4L * edges, "at least four passes of the edges");
        });

        check("many equal-length critical paths choose the smallest sequence", () -> {
            StringBuilder script = new StringBuilder();
            for (int i = 0; i < 16; i++) {
                script.append("addVertex p").append(String.format("%02d", i)).append('\n');
            }
            for (int i = 0; i < 15; i++) {
                for (int j = i + 1; j < 16; j++) {
                    script.append("addEdge p").append(String.format("%02d", i)).append(" p")
                            .append(String.format("%02d", j)).append(' ').append(j - i).append('\n');
                }
            }
            script.append("criticalPath\n");
            RunResult result = runScript(script.toString());
            assertEquals("[p00, p01, p02, p03, p04, p05, p06, p07, p08, p09, "
                    + "p10, p11, p12, p13, p14, p15] = 15\n", result.output());
        });

        check("wide heap stress emits in order", () -> {
            StringBuilder script = new StringBuilder();
            for (int i = 0; i < 150; i++) {
                script.append("addVertex s").append(String.format("%03d", i)).append('\n');
            }
            script.append("toposort\n");
            RunResult result = runScript(script.toString());
            assertTrue(result.output().startsWith("[s000, s001, s002, "), "sorted order");
            assertTrue(result.output().endsWith("s149]\n"), "ends at s149");
            assertEquals(150L, result.heapPushes());
        });
    }

    // -- source decoding --------------------------------------------------------

    private static void sourceChecks() {
        check("decode plain ascii", () -> {
            assertEquals("addVertex a\n", SourceReader.decode("addVertex a\n".getBytes(StandardCharsets.UTF_8), "x"));
        });

        check("decode Korean and emoji", () -> {
            String text = "addVertex 안녕\naddEdge 안녕 \uD83D\uDC4B 3\n";
            assertEquals(text, SourceReader.decode(text.getBytes(StandardCharsets.UTF_8), "x"));
        });

        check("one leading BOM dropped", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a'};
            assertEquals("a", SourceReader.decode(data, "x"));
        });

        check("second BOM kept", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'a'};
            assertEquals("\uFEFFa", SourceReader.decode(data, "x"));
        });

        check("invalid UTF-8 reports byte offset", () -> {
            byte[] data = "ok\n".getBytes(StandardCharsets.UTF_8);
            byte[] broken = Arrays.copyOf(data, data.length + 1);
            broken[data.length] = (byte) 0xFF;
            try {
                SourceReader.decode(broken, "s.dag");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s.dag' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });

        check("overlong and surrogate sequences rejected", () -> {
            byte[][] bad = {
                    {(byte) 0xC0, (byte) 0x80},
                    {(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                    {(byte) 0xF4, (byte) 0x90, (byte) 0x80, (byte) 0x80}};
            for (byte[] data : bad) {
                try {
                    SourceReader.decode(data, "x");
                    throw new AssertionError("expected InputException");
                } catch (InputException e) {
                    assertEquals("'x' is not valid UTF-8 (byte offset 0).", e.getMessage());
                }
            }
        });

        check("splitLines handles LF, CRLF and bare CR", () -> {
            assertEquals(List.of("a", "b", "c", "d"), SourceReader.splitLines("a\nb\r\nc\rd"));
            assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb\n"));
            assertEquals(List.of(), SourceReader.splitLines(""));
            assertEquals(List.of("a", "", "b"), SourceReader.splitLines("a\n\nb"));
        });

        check("NUL bytes survive decoding", () -> {
            byte[] data = "addVertex a\u0000b\n".getBytes(StandardCharsets.UTF_8);
            assertEquals("addVertex a\u0000b\n", SourceReader.decode(data, "x"));
        });
    }

    // -- parser ---------------------------------------------------------------

    private static void parserChecks() {
        check("parseWeight accepts zero, leading zeros and the maximum", () -> {
            assertEquals(0L, ScriptParser.parseWeight("0", 1, 1));
            assertEquals(7L, ScriptParser.parseWeight("0007", 1, 1));
            assertEquals(Long.MAX_VALUE, ScriptParser.parseWeight("9223372036854775807", 1, 1));
        });

        check("parseWeight rejects signs and decimals", () -> {
            for (String token : new String[] {"-1", "+1", "1.5", "1e3", "abc", "3가"}) {
                try {
                    ScriptParser.parseWeight(token, 2, 9);
                    throw new AssertionError("expected ScriptException");
                } catch (ScriptException e) {
                    assertEquals("invalid weight '" + token + "': expected a non-negative integer.",
                            e.getMessage());
                    assertEquals(2, e.line());
                    assertEquals(9, e.column());
                }
            }
        });

        check("parseWeight rejects values above the maximum", () -> {
            try {
                ScriptParser.parseWeight("9223372036854775808", 3, 4);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("invalid weight '9223372036854775808': exceeds 9223372036854775807.",
                        e.getMessage());
                assertEquals(3, e.line());
                assertEquals(4, e.column());
            }
        });

        check("blank and comment lines are skipped", () -> {
            assertEquals(null, ScriptParser.parseLine("", 1));
            assertEquals(null, ScriptParser.parseLine("   \t ", 1));
            assertEquals(null, ScriptParser.parseLine("  # comment", 1));
            assertEquals(null, ScriptParser.parseLine("#", 1));
        });

        check("addVertex parses column in code points", () -> {
            Op op = ScriptParser.parseLine("  addVertex  가 ", 4);
            assertTrue(op != null, "op parsed");
            assertEquals("addVertex", op.kind());
            assertEquals(List.of("가"), op.args());
            assertEquals(4, op.line());
            assertEquals(3, op.column());
        });

        check("addEdge parses weight and endpoints", () -> {
            Op op = ScriptParser.parseLine("addEdge a b 42", 2);
            assertEquals("addEdge", op.kind());
            assertEquals(List.of("a", "b"), op.args());
            assertEquals(42L, op.weight());
        });

        check("tabs separate tokens", () -> {
            Op op = ScriptParser.parseLine("addEdge\tu\tv\t007", 1);
            assertEquals(List.of("u", "v"), op.args());
            assertEquals(7L, op.weight());
        });

        check("inline hash is part of a name", () -> {
            Op op = ScriptParser.parseLine("addVertex #tag", 1);
            assertEquals(List.of("#tag"), op.args());
        });

        check("unknown command reports its column", () -> {
            try {
                ScriptParser.parseLine("  union a b", 5);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("unknown command 'union'.", e.getMessage());
                assertEquals(5, e.line());
                assertEquals(3, e.column());
            }
        });

        check("missing arguments messages and columns", () -> {
            try {
                ScriptParser.parseLine("addVertex", 1);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("addVertex requires an argument.", e.getMessage());
                assertEquals(10, e.column());
            }
            try {
                ScriptParser.parseLine("  addEdge a 3", 2);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("addEdge requires 3 arguments.", e.getMessage());
                assertEquals(2, e.line());
                assertEquals(10, e.column());
            }
        });

        check("extra argument reports the token column", () -> {
            try {
                ScriptParser.parseLine("toposort now", 7);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("unexpected argument 'now'.", e.getMessage());
                assertEquals(7, e.line());
                assertEquals(10, e.column());
            }
            try {
                ScriptParser.parseLine("addVertex a b", 1);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("unexpected argument 'b'.", e.getMessage());
                assertEquals(13, e.column());
            }
        });

        check("weight error column counts code points", () -> {
            try {
                ScriptParser.parseLine("addEdge 한글 \uD83D\uDC4B -3", 1);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals("invalid weight '-3': expected a non-negative integer.", e.getMessage());
                assertEquals(14, e.column());
            }
        });

        check("parse stops at the first error", () -> {
            try {
                ScriptParser.parse(List.of("addVertex a", "nope", "addVertex b"));
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals("unknown command 'nope'.", e.getMessage());
            }
        });
    }

    // -- engine ---------------------------------------------------------------

    private static void engineChecks() {
        check("empty script result", () -> {
            RunResult result = runScript("");
            assertEquals("", result.output());
            assertEquals(0, result.vertices());
            assertEquals(0L, result.operations());
            assertEquals(null, result.lastDuration());
            assertEquals(null, result.lastOrder());
            assertEquals(null, result.lastCriticalPath());
        });

        check("queries and outputs through the engine", () -> {
            String script = String.join("\n",
                    "addVertex b", "addVertex a", "vertices", "edges", "empty",
                    "addEdge a b 4", "vertices", "edges", "empty", "toposort",
                    "schedule", "criticalPath", "dump");
            RunResult result = runScript(script);
            assertEquals("2\n0\nfalse\n2\n1\nfalse\n"
                    + "[a, b]\n"
                    + "a: earliest=0, latest=0, slack=0\n"
                    + "b: earliest=4, latest=4, slack=0\n"
                    + "[a, b] = 4\n"
                    + "a: [b(4)]\n"
                    + "b: []\n", result.output());
            assertEquals(2, result.vertices());
            assertEquals(2, result.peakVertices());
            assertEquals(1, result.edges());
            assertEquals(1, result.peakEdges());
            assertEquals(13L, result.operations());
            assertEquals(3L, result.adds());
            assertEquals(1L, result.topoRuns());
            assertEquals(1L, result.scheduleRuns());
            assertEquals(1L, result.criticalRuns());
            assertEquals(Long.valueOf(4L), result.lastDuration());
            assertEquals(List.of("a", "b"), result.lastOrder());
            assertEquals(List.of("a", "b"), result.lastCriticalPath());
        });

        check("schedule on an empty graph prints nothing", () -> {
            RunResult result = runScript("schedule");
            assertEquals("", result.output());
            assertEquals(Long.valueOf(0L), result.lastDuration());
            assertEquals(List.of(), result.lastOrder());
            assertEquals(null, result.lastCriticalPath());
        });

        check("toposort on an empty graph", () -> {
            RunResult result = runScript("toposort");
            assertEquals("[]\n", result.output());
            assertEquals(List.of(), result.lastOrder());
            assertEquals(null, result.lastDuration());
        });

        check("criticalPath on an empty graph", () -> {
            RunResult result = runScript("criticalPath");
            assertEquals("[] = 0\n", result.output());
            assertEquals(List.of(), result.lastCriticalPath());
            assertEquals(List.of(), result.lastOrder());
            assertEquals(Long.valueOf(0L), result.lastDuration());
        });

        check("peaks survive clear", () -> {
            RunResult result = runScript(String.join("\n",
                    "addVertex a", "addVertex b", "addEdge a b 1", "clear",
                    "addVertex c", "vertices", "edges"));
            assertEquals("1\n0\n", result.output());
            assertEquals(1, result.vertices());
            assertEquals(2, result.peakVertices());
            assertEquals(0, result.edges());
            assertEquals(1, result.peakEdges());
            assertEquals(null, result.lastDuration());
            assertEquals(null, result.lastOrder());
            assertEquals(null, result.lastCriticalPath());
        });

        check("last results survive later queries", () -> {
            RunResult result = runScript(String.join("\n",
                    "addVertex a", "addVertex b", "addEdge a b 2", "criticalPath", "vertices", "toposort"));
            assertEquals("[a, b] = 2\n2\n[a, b]\n", result.output());
            assertEquals(Long.valueOf(2L), result.lastDuration());
            assertEquals(List.of("a", "b"), result.lastCriticalPath());
            assertEquals(List.of("a", "b"), result.lastOrder());
        });

        check("duplicate vertex error position", () -> {
            assertScriptError(() -> runScript("  addVertex a\naddVertex a"),
                    2, 1, "vertex 'a' already exists.");
        });

        check("missing vertex error position in addEdge", () -> {
            assertScriptError(() -> runScript("addVertex a\n  addEdge a b 3"),
                    2, 3, "vertex 'b' does not exist.");
        });

        check("self-loop error position", () -> {
            assertScriptError(() -> runScript("addVertex a\naddEdge a a 1"),
                    2, 1, "self-loop on 'a' is not allowed.");
        });

        check("cycle error position", () -> {
            assertScriptError(() -> runScript(
                    "addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\n  toposort"),
                    5, 3, "cycle detected: [a, b].");
        });

        check("overflow error position", () -> {
            assertScriptError(() -> runScript(
                    "addVertex a\naddVertex b\naddVertex c\n"
                            + "addEdge a b 9223372036854775807\naddEdge b c 1\nschedule"),
                    6, 1, "earliest time overflow on edge 'b' -> 'c'.");
        });

        check("syntax error beats earlier runtime error", () -> {
            assertScriptError(() -> runScript("addVertex a\naddVertex a\nbogus"),
                    3, 1, "unknown command 'bogus'.");
        });

        check("runtime failure stops remaining operations", () -> {
            assertScriptError(() -> runScript("toposort\naddVertex a\naddVertex a\ntoposort"),
                    3, 1, "vertex 'a' already exists.");
        });

        check("clear then error reports the later position", () -> {
            assertScriptError(() -> runScript(
                    "addVertex a\nschedule\nclear\ncriticalPath\naddVertex a\naddVertex a"),
                    6, 1, "vertex 'a' already exists.");
        });
    }

    // -- reports --------------------------------------------------------------

    private static RunResult sampleResult() {
        return new RunResult(3, 4, 2, 3, 9L, 4L, 1L, 1L, 1L, 5L, 5L, 3L, 12L,
                Long.valueOf(7L), List.of("a", "b", "c"), List.of("a", "c"), "a\n");
    }

    private static void reportChecks() {
        check("jsonQuote escapes and keeps non-ASCII", () -> {
            assertEquals("\"abc\"", Report.jsonQuote("abc"));
            assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c"));
            assertEquals("\"a\\nb\\rc\\td\"", Report.jsonQuote("a\nb\rc\td"));
            assertEquals("\"\\b\\f\"", Report.jsonQuote("\b\f"));
            assertEquals("\"\\u0000\\u0001\\u001f\"", Report.jsonQuote("\u0000\u0001\u001f"));
            assertEquals("\"가\uD83D\uDC4B\"", Report.jsonQuote("가\uD83D\uDC4B"));
        });

        check("stats report rows and padding", () -> {
            String text = Report.renderStats(sampleResult());
            String[] lines = text.split("\n");
            assertEquals(16, lines.length);
            for (String line : lines) {
                assertEquals("  ", line.substring(20, 22));
            }
            assertEquals("lastDuration          7", lines[13]);
            assertEquals("lastOrder             [a, b, c]", lines[14]);
            assertEquals("lastCriticalPath      [a, c]", lines[15]);
        });

        check("stats report dashes for absent values", () -> {
            RunResult result = new RunResult(3, 4, 2, 3, 9L, 4L, 1L, 1L, 1L, 5L, 5L, 3L, 12L,
                    null, null, null, "a\n");
            String[] lines = Report.renderStats(result).split("\n");
            assertEquals("lastDuration          -", lines[13]);
            assertEquals("lastOrder             -", lines[14]);
            assertEquals("lastCriticalPath      -", lines[15]);
        });

        check("stats report empty lists as brackets", () -> {
            RunResult result = new RunResult(0, 0, 0, 0, 1L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L,
                    0L, List.of(), List.of(), "[] = 0\n");
            String[] lines = Report.renderStats(result).split("\n");
            assertEquals("lastOrder             []", lines[14]);
            assertEquals("lastCriticalPath      []", lines[15]);
        });

        check("stats report key order", () -> {
            String[] lines = Report.renderStats(sampleResult()).split("\n");
            String[] expected = {"vertices", "peakVertices", "edges", "peakEdges", "operations",
                    "adds", "topoRuns", "scheduleRuns", "criticalRuns", "heapPushes", "heapPops",
                    "comparisons", "edgesExamined", "lastDuration", "lastOrder", "lastCriticalPath"};
            for (int i = 0; i < expected.length; i++) {
                assertEquals(expected[i], lines[i].substring(0, expected[i].length()));
            }
        });

        check("json report fields", () -> {
            String text = Report.renderJson(sampleResult());
            assertEquals("{\n"
                    + "  \"vertices\": 3,\n"
                    + "  \"peakVertices\": 4,\n"
                    + "  \"edges\": 2,\n"
                    + "  \"peakEdges\": 3,\n"
                    + "  \"operations\": 9,\n"
                    + "  \"adds\": 4,\n"
                    + "  \"topoRuns\": 1,\n"
                    + "  \"scheduleRuns\": 1,\n"
                    + "  \"criticalRuns\": 1,\n"
                    + "  \"heapPushes\": 5,\n"
                    + "  \"heapPops\": 5,\n"
                    + "  \"comparisons\": 3,\n"
                    + "  \"edgesExamined\": 12,\n"
                    + "  \"lastDuration\": 7,\n"
                    + "  \"lastOrder\": [\"a\", \"b\", \"c\"],\n"
                    + "  \"lastCriticalPath\": [\"a\", \"c\"]\n"
                    + "}\n", text);
        });
    }

    private static void jsonChecks() {
        check("json nulls for absent values", () -> {
            RunResult result = new RunResult(0, 0, 0, 0, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L,
                    null, null, null, "");
            String text = Report.renderJson(result);
            assertTrue(text.contains("  \"lastDuration\": null,\n"), "duration null");
            assertTrue(text.contains("  \"lastOrder\": null,\n"), "order null");
            assertTrue(text.contains("  \"lastCriticalPath\": null\n"), "critical null");
        });

        check("json empty lists stay arrays", () -> {
            RunResult result = new RunResult(0, 0, 0, 0, 1L, 0L, 0L, 0L, 1L, 0L, 0L, 0L, 0L,
                    0L, List.of(), List.of(), "[] = 0\n");
            String text = Report.renderJson(result);
            assertTrue(text.contains("  \"lastOrder\": [],\n"), "empty order");
            assertTrue(text.contains("  \"lastCriticalPath\": []\n"), "empty critical path");
        });

        check("json keeps non-ASCII and escapes readable", () -> {
            RunResult result = new RunResult(2, 2, 1, 1, 4L, 3L, 0L, 0L, 1L, 2L, 2L, 0L, 6L,
                    3L, List.of("안녕", "a\"b", "\uD83D\uDC4B"), List.of("\ue000", "\uD83D\uDC4B"),
                    "");
            String text = Report.renderJson(result);
            assertTrue(text.contains("  \"lastOrder\": [\"안녕\", \"a\\\"b\", \"\uD83D\uDC4B\"],\n"),
                    "order json");
            assertTrue(text.contains("  \"lastCriticalPath\": [\"\ue000\", \"\uD83D\uDC4B\"]\n"),
                    "critical json");
        });
    }

    // -- CLI ------------------------------------------------------------------

    private static void cliUsageChecks() {
        check("cli defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertFalse(options.asJson(), "json false");
            assertFalse(options.asStats(), "stats false");
            assertFalse(options.wantHelp(), "help false");
        });

        check("cli flags and positional", () -> {
            assertTrue(Cli.parseArgs(new String[] {"--json"}).asJson(), "json");
            assertTrue(Cli.parseArgs(new String[] {"--stats"}).asStats(), "stats");
            Cli.Options options = Cli.parseArgs(new String[] {"script.dag", "--stats"});
            assertEquals("script.dag", options.file());
            assertTrue(options.asStats(), "stats after file");
            Cli.Options dashed = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", dashed.file());
            assertFalse(dashed.asStats(), "double dash ends options");
        });

        check("cli unknown option", () -> {
            try {
                Cli.parseArgs(new String[] {"--bogus"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("unknown option '--bogus'.", e.getMessage());
            }
        });

        check("cli too many files", () -> {
            try {
                Cli.parseArgs(new String[] {"a.dag", "b.dag"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("expected at most one input file, got 2.", e.getMessage());
            }
        });

        check("cli conflict", () -> {
            try {
                Cli.parseArgs(new String[] {"--json", "--stats"});
                throw new AssertionError("expected UsageException");
            } catch (Cli.UsageException e) {
                assertEquals("options '--json' and '--stats' cannot be used together.",
                        e.getMessage());
            }
        });

        check("cli help skips validation and prints usage", () -> {
            assertEquals(true, Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp());
            CliResult result = cli("--help");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
            assertEquals(Cli.USAGE, cli("-h").out());
        });

        check("cli usage error message", () -> {
            CliResult result = cli("--nope");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--nope'.\n"
                    + "Try 'dagops --help' for more information.\n", result.err());
        });

        check("cli json and stats conflict exit", () -> {
            CliResult result = cli("--json", "--stats");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("cannot be used together"), "conflict message");
        });
    }

    private static void cliRunChecks() {
        check("cli stdin script", () -> {
            CliResult result = cli(new String[0],
                    "addVertex a\naddVertex b\naddEdge a b 3\ntoposort\ncriticalPath\n"
                            .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a, b]\n[a, b] = 3\n", result.out());
            assertEquals("", result.err());
        });

        check("cli stdin with dash", () -> {
            CliResult result = cli(new String[] {"-"}, "addVertex a\nempty\n"
                    .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("false\n", result.out());
        });

        check("cli file input", () -> {
            Path path = write("script.dag",
                    "addVertex a\naddVertex b\naddEdge a b 2\nschedule\n"
                            .getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("a: earliest=0, latest=0, slack=0\n"
                    + "b: earliest=2, latest=2, slack=0\n", result.out());
            assertEquals("", result.err());
        });

        check("cli stats and json from file", () -> {
            Path path = write("s.dag", "addVertex a\ntoposort\n"
                    .getBytes(StandardCharsets.UTF_8));
            CliResult stats = cli("--stats", path.toString());
            assertEquals(Cli.EXIT_OK, stats.status());
            assertTrue(stats.out().contains("lastOrder             [a]\n"), "order row");
            assertTrue(stats.out().contains("lastDuration          -\n"), "duration dash");
            CliResult json = cli(path.toString(), "--json");
            assertEquals(Cli.EXIT_OK, json.status());
            assertTrue(json.out().contains("\"lastOrder\": [\"a\"]"), "order json");
            assertTrue(json.out().contains("\"lastDuration\": null"), "duration null");
        });

        check("cli script error exit and message", () -> {
            CliResult result = cli(new String[0],
                    "addVertex a\naddVertex a\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: vertex 'a' already exists.\n",
                    result.err());
        });

        check("cli runtime error prints no partial output", () -> {
            CliResult result = cli(new String[0],
                    "addVertex a\nvertices\naddVertex a\nvertices\n"
                            .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertTrue(result.err().contains("line 3"), "line 3 reported");
        });

        check("cli cycle error", () -> {
            CliResult result = cli(new String[0],
                    "addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ntoposort\n"
                            .getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 5, column 1: cycle detected: [a, b].\n",
                    result.err());
        });

        check("cli BOM and CRLF", () -> {
            byte[] script = ("\uFEFFaddVertex a\r\naddVertex b\r\naddEdge a b 1\r\ntoposort\r\n")
                    .getBytes(StandardCharsets.UTF_8);
            CliResult result = cli(new String[0], script);
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a, b]\n", result.out());
        });

        check("cli bare CR", () -> {
            CliResult result = cli(new String[0],
                    "addVertex a\raddVertex b\rtoposort\r".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a, b]\n", result.out());
        });

        check("cli Korean error message", () -> {
            CliResult result = cli(new String[0],
                    "addVertex 가\naddVertex 가\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: <stdin>: line 2, column 1: vertex '가' already exists.\n",
                    result.err());
        });

        check("cli comment-only script", () -> {
            CliResult result = cli(new String[0],
                    "# only a comment\n\n   \n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
    }

    private static void cliInputChecks() {
        check("missing file exits three", () -> {
            CliResult result = cli("no-such-file.dag");
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: cannot read 'no-such-file.dag': No such file or directory\n",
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
            byte[] data = "addVertex a\n".getBytes(StandardCharsets.UTF_8);
            byte[] broken = Arrays.copyOf(data, data.length + 2);
            broken[data.length] = (byte) 0xFF;
            broken[data.length + 1] = '\n';
            Path path = write("bad-utf8.dag", broken);
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 12).\n",
                    result.err());
        });

        check("invalid UTF-8 from stdin names stdin", () -> {
            byte[] data = "addVertex a\n".getBytes(StandardCharsets.UTF_8);
            byte[] broken = Arrays.copyOf(data, data.length + 2);
            broken[data.length] = (byte) 0xFF;
            broken[data.length + 1] = '\n';
            CliResult result = cli(new String[0], broken);
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '<stdin>' is not valid UTF-8 (byte offset 12).\n",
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
