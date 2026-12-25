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
 * Day 13 — tests for the graph, the binary min-heap, source decoding, script
 * parsing, the engine, the two reports and the CLI.
 *
 * <p>Dependency-free on purpose: a tiny assertion harness replaces JUnit, so
 * the project builds with nothing but a JDK. Run with
 * {@code java -cp out GraphOpsTest}; the process exits with status 1 if
 * anything fails.
 */
public final class GraphOpsTest {

    private static int passed;
    private static final List<String> failures = new ArrayList<>();
    private static Path tempDir;

    private GraphOpsTest() {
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
        tempDir = Files.createTempDirectory("graphops-test-");
        heapChecks();
        undirectedChecks();
        directedChecks();
        traversalChecks();
        dijkstraChecks();
        randomizedChecks();
        stressChecks();
        sourceChecks();
        parserChecks();
        engineChecks();
        formatChecks();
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

    private static void assertGraphError(Check body, String expectedMessage) {
        try {
            body.run();
        } catch (GraphException e) {
            if (!expectedMessage.equals(e.getMessage())) {
                throw new AssertionError("expected message <" + expectedMessage + "> but was <"
                        + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected GraphException but got " + thrown);
        }
        throw new AssertionError("expected GraphException to be thrown");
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
        return ScriptParser.parse(SourceReader.splitLines(script));
    }

    private static RunResult runScript(String script) throws ScriptException {
        return Engine.execute(parse(script), Graph.UNDIRECTED);
    }

    private static RunResult runScript(String script, String variant) throws ScriptException {
        return Engine.execute(parse(script), variant);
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

    private static Graph undirected(Object[][] edges) {
        Graph graph = new Graph(Graph.UNDIRECTED);
        for (Object[] edge : edges) {
            graph.addEdge((String) edge[0], (String) edge[1], ((Number) edge[2]).longValue());
        }
        return graph;
    }

    private static Graph directed(Object[][] edges) {
        Graph graph = new Graph(Graph.DIRECTED);
        for (Object[] edge : edges) {
            graph.addEdge((String) edge[0], (String) edge[1], ((Number) edge[2]).longValue());
        }
        return graph;
    }

    private static List<Graph.Edge> edges(Object... pairs) {
        List<Graph.Edge> result = new ArrayList<>();
        for (int index = 0; index < pairs.length; index += 2) {
            result.add(new Graph.Edge((String) pairs[index],
                    ((Number) pairs[index + 1]).longValue()));
        }
        return result;
    }

    private static List<Graph.Distance> distances(Object... pairs) {
        List<Graph.Distance> result = new ArrayList<>();
        for (int index = 0; index < pairs.length; index += 2) {
            Object value = pairs[index + 1];
            if (value == null) {
                result.add(new Graph.Distance((String) pairs[index], 0L, false));
            } else {
                result.add(new Graph.Distance((String) pairs[index],
                        ((Number) value).longValue(), true));
            }
        }
        return result;
    }

    // -- binary min-heap ----------------------------------------------------

    private static void heapChecks() {
        check("heap starts empty", () -> {
            Graph.MinHeap heap = new Graph.MinHeap();
            assertTrue(heap.isEmpty(), "new heap should be empty");
        });

        check("heap orders by distance then index", () -> {
            Graph.MinHeap heap = new Graph.MinHeap();
            long[][] entries = {{5, 1}, {2, 3}, {2, 1}, {7, 0}, {1, 4}};
            for (long[] entry : entries) {
                heap.push(entry[0], (int) entry[1]);
            }
            List<String> popped = new ArrayList<>();
            while (!heap.isEmpty()) {
                Graph.MinHeap.Entry entry = heap.pop();
                popped.add(entry.distance() + ":" + entry.vertex());
            }
            assertEquals(List.of("1:4", "2:1", "2:3", "5:1", "7:0"), popped);
        });

        check("heap interleaved values", () -> {
            Graph.MinHeap heap = new Graph.MinHeap();
            heap.push(10, 0);
            heap.push(3, 1);
            Graph.MinHeap.Entry first = heap.pop();
            assertEquals(3L, first.distance());
            assertEquals(1, first.vertex());
            heap.push(1, 2);
            heap.push(3, 0);
            Graph.MinHeap.Entry second = heap.pop();
            assertEquals(1L, second.distance());
            assertEquals(2, second.vertex());
            Graph.MinHeap.Entry third = heap.pop();
            assertEquals(3L, third.distance());
            assertEquals(0, third.vertex());
            Graph.MinHeap.Entry fourth = heap.pop();
            assertEquals(10L, fourth.distance());
            assertTrue(heap.isEmpty(), "heap should be empty after popping everything");
        });

        check("heap reverse insertion pops ascending", () -> {
            Graph.MinHeap heap = new Graph.MinHeap();
            for (int value = 30; value > 0; value--) {
                heap.push(value, value);
            }
            long previous = -1;
            while (!heap.isEmpty()) {
                long distance = heap.pop().distance();
                assertTrue(distance > previous, "pop order must be ascending");
                previous = distance;
            }
        });
    }

    // -- undirected basics --------------------------------------------------

    private static void undirectedChecks() {
        check("empty graph state", () -> {
            Graph graph = new Graph();
            assertEquals(Graph.UNDIRECTED, graph.variant());
            assertEquals(0, graph.vertexCount());
            assertEquals(0, graph.edgeCount());
            assertEquals(List.of(), graph.vertexNames());
            assertEquals(List.of(), graph.dumpLines());
            assertTrue(graph.queryEmpty(), "new graph is empty");
            assertEquals(List.of(), graph.components());
        });

        check("unknown variant rejected", () ->
                assertThrowsIllegalArgument(() -> new Graph("mixed")));

        check("addVertex keeps sorted order and counts adds", () -> {
            Graph graph = new Graph();
            graph.addVertex("b");
            graph.addVertex("a");
            assertEquals(2, graph.vertexCount());
            assertEquals(List.of("a", "b"), graph.vertexNames());
            assertEquals(2L, graph.adds());
        });

        check("duplicate addVertex errors", () -> {
            Graph graph = new Graph();
            graph.addVertex("a");
            assertGraphError(() -> graph.addVertex("a"), "vertex 'a' already exists.");
            assertEquals(1L, graph.adds());
        });

        check("addEdge auto-adds vertices", () -> {
            Graph graph = new Graph();
            graph.addEdge("b", "a", 3);
            assertEquals(List.of("a", "b"), graph.vertexNames());
            assertEquals(1, graph.edgeCount());
            assertEquals(1L, graph.adds());
            assertEquals(1, graph.degree("a"));
            assertEquals(1, graph.degree("b"));
        });

        check("undirected edge is stored both ways", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 4}});
            assertTrue(graph.hasEdge("a", "b"), "a-b exists");
            assertTrue(graph.hasEdge("b", "a"), "b-a exists");
            assertEquals(edges("b", 4), graph.neighbors("a"));
            assertEquals(edges("a", 4), graph.neighbors("b"));
            assertEquals(1, graph.edgeCount());
        });

        check("neighbors sorted by code point", () -> {
            Graph graph = undirected(new Object[][] {
                    {"m", "👋", 1}, {"m", "b", 2}, {"m", "안녕", 3}, {"m", "\ue000", 4},
                    {"m", "a", 5}});
            assertEquals(edges("a", 5, "b", 2, "안녕", 3, "\ue000", 4, "👋", 1),
                    graph.neighbors("m"));
        });

        check("addEdge replaces weight", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 4}});
            graph.addEdge("a", "b", 9);
            assertEquals(edges("b", 9), graph.neighbors("a"));
            assertEquals(edges("a", 9), graph.neighbors("b"));
            assertEquals(1, graph.edgeCount());
            assertEquals(2L, graph.adds());
            graph.addEdge("b", "a", 2);
            assertEquals(edges("b", 2), graph.neighbors("a"));
            assertEquals(1, graph.edgeCount());
        });

        check("self-loop rejected", () -> {
            Graph graph = new Graph();
            assertGraphError(() -> graph.addEdge("a", "a", 1), "self-loop on 'a' is not allowed.");
            assertEquals(0, graph.vertexCount());
            assertEquals(0L, graph.adds());
        });

        check("removeEdge removes both directions", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 4}, {"b", "c", 1}});
            graph.removeEdge("a", "b");
            assertFalse(graph.hasEdge("a", "b"), "a-b gone");
            assertFalse(graph.hasEdge("b", "a"), "b-a gone");
            assertEquals(1, graph.edgeCount());
            assertEquals(1L, graph.removes());
            assertEquals(0, graph.degree("a"));
            assertEquals(1, graph.degree("b"));
            graph.removeEdge("c", "b");
            assertEquals(0, graph.edgeCount());
            assertEquals(2L, graph.removes());
        });

        check("remove missing edge errors", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}});
            assertGraphError(() -> graph.removeEdge("a", "z"), "edge 'a' -> 'z' not found.");
            assertGraphError(() -> graph.removeEdge("z", "a"), "edge 'z' -> 'a' not found.");
            assertGraphError(() -> graph.removeEdge("a", "a"), "edge 'a' -> 'a' not found.");
            assertEquals(0L, graph.removes());
        });

        check("hasEdge missing vertex is false", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}});
            assertFalse(graph.hasEdge("a", "z"), "a-z false");
            assertFalse(graph.hasEdge("z", "z"), "z-z false");
            assertFalse(graph.hasEdge("a", "a"), "a-a false");
        });

        check("neighbors and degree missing vertex error", () -> {
            Graph graph = new Graph();
            assertGraphError(() -> graph.neighbors("ghost"), "vertex 'ghost' not found.");
            assertGraphError(() -> graph.degree("ghost"), "vertex 'ghost' not found.");
        });

        check("unicode and NUL vertex names", () -> {
            Graph graph = new Graph();
            graph.addEdge("안녕", "a\0b", 2);
            graph.addEdge("👋", "a\0b", 3);
            assertEquals(List.of("a\0b", "안녕", "👋"), graph.vertexNames());
            assertEquals(edges("안녕", 2, "👋", 3), graph.neighbors("a\0b"));
            assertTrue(graph.hasEdge("안녕", "a\0b"), "NUL edge exists");
        });

        check("dump lines", () -> {
            Graph graph = new Graph();
            graph.addVertex("z");
            graph.addEdge("b", "a", 2);
            graph.addEdge("b", "c", 1);
            assertEquals(List.of("a: [b(2)]", "b: [a(2), c(1)]", "c: [b(1)]", "z: []"),
                    graph.dumpLines());
        });

        check("clear keeps counters", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}});
            graph.queryVertices();
            graph.clear();
            assertEquals(0, graph.vertexCount());
            assertEquals(0, graph.edgeCount());
            assertEquals(1L, graph.adds());
            assertEquals(1L, graph.lookups());
            graph.addEdge("c", "d", 2);
            assertEquals(2, graph.vertexCount());
        });

        check("query counters", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}});
            assertEquals(2, graph.queryVertices());
            assertEquals(1, graph.queryEdges());
            assertFalse(graph.queryEmpty(), "graph is not empty");
            assertEquals(3L, graph.lookups());
        });
    }

    private static void assertThrowsIllegalArgument(Check body) {
        try {
            body.run();
        } catch (IllegalArgumentException e) {
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected IllegalArgumentException but got " + thrown);
        }
        throw new AssertionError("expected IllegalArgumentException to be thrown");
    }

    // -- directed basics ----------------------------------------------------

    private static void directedChecks() {
        check("directed edge is one way", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 4}});
            assertTrue(graph.hasEdge("a", "b"), "a->b exists");
            assertFalse(graph.hasEdge("b", "a"), "b->a does not exist");
            assertEquals(edges("b", 4), graph.neighbors("a"));
            assertEquals(List.of(), graph.neighbors("b"));
            assertEquals(1, graph.degree("a"));
            assertEquals(0, graph.degree("b"));
            assertEquals(1, graph.edgeCount());
        });

        check("reverse arc is a separate edge", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 4}});
            graph.addEdge("b", "a", 7);
            assertEquals(2, graph.edgeCount());
            assertEquals(edges("b", 4), graph.neighbors("a"));
            assertEquals(edges("a", 7), graph.neighbors("b"));
        });

        check("remove directed edge only", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 4}, {"b", "a", 7}});
            graph.removeEdge("a", "b");
            assertFalse(graph.hasEdge("a", "b"), "a->b gone");
            assertTrue(graph.hasEdge("b", "a"), "b->a remains");
            assertEquals(1, graph.edgeCount());
        });

        check("replace directed weight", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 1}});
            graph.addEdge("a", "b", 5);
            assertEquals(edges("b", 5), graph.neighbors("a"));
            assertEquals(1, graph.edgeCount());
        });

        check("dump directed", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 1}, {"a", "c", 2}});
            assertEquals(List.of("a: [b(1), c(2)]", "b: []", "c: []"), graph.dumpLines());
        });
    }

    // -- traversals ---------------------------------------------------------

    private static Graph traversalGraph() {
        Graph graph = undirected(new Object[][] {
                {"a", "b", 1}, {"a", "c", 1}, {"b", "d", 1}, {"c", "d", 1}, {"c", "e", 1},
                {"d", "f", 1}, {"e", "f", 1}});
        graph.addVertex("x");
        return graph;
    }

    private static void traversalChecks() {
        check("bfs order", () -> {
            Graph graph = traversalGraph();
            assertEquals(List.of("a", "b", "c", "d", "e", "f"), graph.bfs("a"));
            assertEquals(List.of("d", "b", "c", "f", "a", "e"), graph.bfs("d"));
            assertEquals(List.of("x"), graph.bfs("x"));
        });

        check("dfs order iterative reverse pushes", () -> {
            Graph graph = traversalGraph();
            assertEquals(List.of("a", "b", "d", "f", "e", "c"), graph.dfs("a"));
            assertEquals(List.of("x"), graph.dfs("x"));
        });

        check("dfs on cycle marks when pushed", () -> {
            Graph graph = undirected(new Object[][] {
                    {"a", "b", 1}, {"b", "c", 1}, {"c", "a", 1}, {"c", "d", 1}});
            assertEquals(List.of("a", "b", "c", "d"), graph.dfs("a"));
        });

        check("directed bfs and dfs follow arcs", () -> {
            Graph graph = directed(new Object[][] {
                    {"a", "b", 1}, {"a", "c", 1}, {"c", "d", 1}, {"b", "e", 1}});
            assertEquals(List.of("a", "b", "c", "e", "d"), graph.bfs("a"));
            assertEquals(List.of("a", "b", "e", "c", "d"), graph.dfs("a"));
            assertEquals(List.of("e"), graph.bfs("e"));
        });

        check("bfs marks on enqueue", () -> {
            Graph graph = undirected(new Object[][] {
                    {"s", "a", 1}, {"s", "b", 1}, {"a", "c", 1}, {"b", "c", 1}});
            assertEquals(List.of("s", "a", "b", "c"), graph.bfs("s"));
        });

        check("traversal counts", () -> {
            Graph graph = traversalGraph();
            graph.bfs("a");
            graph.dfs("a");
            graph.connected("a", "f");
            graph.components();
            assertEquals(4L, graph.traversals());
        });

        check("missing start errors", () -> {
            Graph graph = traversalGraph();
            assertGraphError(() -> graph.bfs("ghost"), "vertex 'ghost' not found.");
            assertGraphError(() -> graph.dfs("ghost"), "vertex 'ghost' not found.");
        });

        check("connected undirected is symmetric", () -> {
            Graph graph = traversalGraph();
            assertTrue(graph.connected("a", "f"), "a-f connected");
            assertTrue(graph.connected("f", "a"), "f-a connected");
            assertTrue(graph.connected("a", "a"), "a-a connected");
            assertFalse(graph.connected("a", "x"), "a-x not connected");
            assertFalse(graph.connected("x", "a"), "x-a not connected");
            assertTrue(graph.connected("x", "x"), "x-x connected");
        });

        check("connected directed is asymmetric", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 1}, {"b", "c", 1}});
            assertTrue(graph.connected("a", "c"), "a reaches c");
            assertFalse(graph.connected("c", "a"), "c does not reach a");
            assertTrue(graph.connected("a", "a"), "a reaches itself");
        });

        check("connected missing errors check first argument first", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}});
            assertGraphError(() -> graph.connected("ghost", "a"), "vertex 'ghost' not found.");
            assertGraphError(() -> graph.connected("a", "ghost"), "vertex 'ghost' not found.");
            assertGraphError(() -> graph.connected("x", "y"), "vertex 'x' not found.");
        });

        check("components undirected", () -> {
            Graph graph = undirected(new Object[][] {{"b", "c", 1}, {"a", "b", 1}, {"e", "d", 1}});
            graph.addVertex("z");
            assertEquals(List.of(List.of("a", "b", "c"), List.of("d", "e"), List.of("z")),
                    graph.components());
        });

        check("components directed are weak", () -> {
            Graph graph = directed(new Object[][] {
                    {"a", "b", 1}, {"b", "c", 1}, {"d", "c", 1}, {"e", "f", 1}});
            graph.addVertex("g");
            assertEquals(List.of(List.of("a", "b", "c", "d"), List.of("e", "f"), List.of("g")),
                    graph.components());
        });

        check("components empty", () ->
                assertEquals(List.of(), new Graph(Graph.DIRECTED).components()));

        check("components isolated vertices", () -> {
            Graph graph = new Graph();
            graph.addVertex("c");
            graph.addVertex("a");
            graph.addVertex("b");
            assertEquals(List.of(List.of("a"), List.of("b"), List.of("c")), graph.components());
        });
    }

    // -- Dijkstra -----------------------------------------------------------

    private static final Object[][] CLRS_EDGES = {
            {"a", "b", 4}, {"a", "c", 1}, {"b", "c", 2}, {"b", "d", 5}, {"c", "d", 8},
            {"c", "e", 10}, {"d", "e", 2}, {"d", "f", 6}, {"e", "f", 3}};

    private static void dijkstraChecks() {
        check("distances undirected", () -> {
            Graph graph = undirected(CLRS_EDGES);
            assertEquals(distances("a", 0, "b", 3, "c", 1, "d", 8, "e", 10, "f", 13),
                    graph.distances("a"));
        });

        check("distances directed", () -> {
            Graph graph = directed(CLRS_EDGES);
            assertEquals(distances("a", null, "b", null, "c", 0, "d", 8, "e", 10, "f", 13),
                    graph.distances("c"));
        });

        check("shortest path undirected", () -> {
            Graph graph = undirected(CLRS_EDGES);
            assertEquals(new Graph.Path(List.of("a", "c", "b", "d", "e", "f"), 13),
                    graph.shortestPath("a", "f"));
            assertEquals(new Graph.Path(List.of("f", "e", "d", "b", "c", "a"), 13),
                    graph.shortestPath("f", "a"));
            assertEquals(new Graph.Path(List.of("a"), 0), graph.shortestPath("a", "a"));
        });

        check("shortest path directed", () -> {
            Graph graph = directed(CLRS_EDGES);
            assertEquals(new Graph.Path(List.of("a", "c", "e", "f"), 14),
                    graph.shortestPath("a", "f"));
        });

        check("unreachable shortest path errors", () -> {
            Graph graph = undirected(CLRS_EDGES);
            graph.addVertex("z");
            assertGraphError(() -> graph.shortestPath("a", "z"), "no path from 'a' to 'z'.");
        });

        check("directed unreachable errors", () -> {
            Graph graph = directed(CLRS_EDGES);
            assertGraphError(() -> graph.shortestPath("f", "a"), "no path from 'f' to 'a'.");
        });

        check("missing start and end errors", () -> {
            Graph graph = undirected(CLRS_EDGES);
            assertGraphError(() -> graph.distances("ghost"), "vertex 'ghost' not found.");
            assertGraphError(() -> graph.shortestPath("ghost", "a"), "vertex 'ghost' not found.");
            assertGraphError(() -> graph.shortestPath("a", "ghost"), "vertex 'ghost' not found.");
        });

        check("zero weight edges", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 0}, {"b", "c", 0}, {"a", "c", 5}});
            assertEquals(distances("a", 0, "b", 0, "c", 0), graph.distances("a"));
            assertEquals(new Graph.Path(List.of("a", "b", "c"), 0), graph.shortestPath("a", "c"));
        });

        check("disconnected vertices are unreachable", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 2}});
            graph.addVertex("z");
            assertEquals(distances("a", 0, "b", 2, "z", null), graph.distances("a"));
        });

        check("tie break deterministic by vertex name", () -> {
            Graph graph = directed(new Object[][] {
                    {"a", "b", 1}, {"a", "c", 1}, {"b", "d", 1}, {"c", "d", 1}});
            assertEquals(new Graph.Path(List.of("a", "b", "d"), 2), graph.shortestPath("a", "d"));
            Graph graph2 = directed(new Object[][] {
                    {"a", "z", 1}, {"a", "b", 1}, {"z", "d", 1}, {"b", "d", 1}});
            assertEquals(new Graph.Path(List.of("a", "b", "d"), 2), graph2.shortestPath("a", "d"));
        });

        check("cycle does not loop forever", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}, {"b", "c", 1}, {"c", "a", 1}});
            assertEquals(distances("a", 0, "b", 1, "c", 1), graph.distances("a"));
        });

        check("dijkstra counters", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 2}, {"a", "c", 5}, {"b", "c", 1}});
            graph.distances("a");
            assertEquals(1L, graph.dijkstraRuns());
            assertEquals(3L, graph.relaxations());
            assertEquals(4L, graph.heapPushes());
            assertEquals(4L, graph.heapPops());
        });

        check("stale heap entry is counted in pops", () -> {
            Graph graph = directed(new Object[][] {{"a", "b", 10}, {"a", "c", 1}, {"c", "b", 1}});
            graph.shortestPath("a", "b");
            assertEquals(4L, graph.heapPushes());
            assertEquals(4L, graph.heapPops());
            assertEquals(3L, graph.relaxations());
        });

        check("weight sum overflow errors", () -> {
            Graph graph = directed(new Object[][] {
                    {"a", "b", Graph.MAX_WEIGHT}, {"b", "c", 1}});
            assertGraphError(() -> graph.distances("a"),
                    "distance overflow on edge 'b' -> 'c'.");
        });

        check("weight sum exactly max is allowed", () -> {
            Graph graph = directed(new Object[][] {
                    {"a", "b", Graph.MAX_WEIGHT - 1}, {"b", "c", 1}});
            assertEquals(distances("a", 0, "b", Graph.MAX_WEIGHT - 1, "c", Graph.MAX_WEIGHT),
                    graph.distances("a"));
        });

        check("dijkstra runs counter", () -> {
            Graph graph = undirected(new Object[][] {{"a", "b", 1}});
            graph.distances("a");
            graph.shortestPath("a", "b");
            assertEquals(2L, graph.dijkstraRuns());
        });
    }

    // -- randomized model comparison ----------------------------------------

    private static List<Graph.Distance> referenceDistances(String variant, String[] names,
            List<long[]> edges, int start) {
        int count = names.length;
        long[] dist = new long[count];
        boolean[] known = new boolean[count];
        boolean[] settled = new boolean[count];
        List<List<long[]>> adjacency = new ArrayList<>();
        for (int index = 0; index < count; index++) {
            adjacency.add(new ArrayList<>());
        }
        for (long[] edge : edges) {
            int u = (int) edge[0];
            int v = (int) edge[1];
            long weight = edge[2];
            adjacency.get(u).add(new long[] {v, weight});
            if (variant.equals(Graph.UNDIRECTED)) {
                adjacency.get(v).add(new long[] {u, weight});
            }
        }
        known[start] = true;
        dist[start] = 0;
        while (true) {
            int best = -1;
            for (int index = 0; index < count; index++) {
                if (settled[index] || !known[index]) {
                    continue;
                }
                if (best < 0 || dist[index] < dist[best]
                        || (dist[index] == dist[best]
                                && KeyOrder.compare(names[index], names[best]) < 0)) {
                    best = index;
                }
            }
            if (best < 0) {
                break;
            }
            settled[best] = true;
            for (long[] edge : adjacency.get(best)) {
                int neighbor = (int) edge[0];
                long candidate = dist[best] + edge[1];
                if (!known[neighbor] || candidate < dist[neighbor]) {
                    known[neighbor] = true;
                    dist[neighbor] = candidate;
                }
            }
        }
        List<Graph.Distance> result = new ArrayList<>();
        for (int index = 0; index < count; index++) {
            result.add(new Graph.Distance(names[index], dist[index], known[index]));
        }
        return result;
    }

    private static void randomizedChecks() {
        check("random graphs match reference", () -> {
            Random random = new Random(20261225L);
            String[] pool = new String[20];
            for (int index = 0; index < pool.length; index++) {
                pool[index] = "v" + index;
            }
            for (String variant : List.of(Graph.UNDIRECTED, Graph.DIRECTED)) {
                for (int round = 0; round < 30; round++) {
                    int vertexCount = 1 + random.nextInt(12);
                    List<String> shuffled = new ArrayList<>(Arrays.asList(pool));
                    java.util.Collections.shuffle(shuffled, random);
                    String[] names = shuffled.subList(0, vertexCount).toArray(new String[0]);
                    Arrays.sort(names, KeyOrder::compare);
                    Graph graph = new Graph(variant);
                    for (String name : names) {
                        graph.addVertex(name);
                    }
                    List<long[]> edges = new ArrayList<>();
                    java.util.Set<String> seen = new java.util.HashSet<>();
                    int edgeAttempts = random.nextInt(26);
                    for (int attempt = 0; attempt < edgeAttempts; attempt++) {
                        int u = random.nextInt(vertexCount);
                        int v = random.nextInt(vertexCount);
                        if (u == v) {
                            continue;
                        }
                        String key = variant.equals(Graph.DIRECTED)
                                ? u + "->" + v
                                : Math.min(u, v) + "-" + Math.max(u, v);
                        if (!seen.add(key)) {
                            continue;
                        }
                        long weight = new long[] {0, 1, 2, 3, 5, 9, 25}[random.nextInt(7)];
                        graph.addEdge(names[u], names[v], weight);
                        edges.add(new long[] {u, v, weight});
                    }
                    for (int start = 0; start < vertexCount; start++) {
                        List<Graph.Distance> expected = referenceDistances(variant, names, edges,
                                start);
                        assertEquals(expected, graph.distances(names[start]));
                    }
                    java.util.Set<String> reached = new java.util.HashSet<>();
                    for (Graph.Distance distance : graph.distances(names[0])) {
                        if (distance.reachable()) {
                            reached.add(distance.name());
                        }
                    }
                    assertEquals(reached, new java.util.HashSet<>(graph.bfs(names[0])));
                    assertEquals(reached, new java.util.HashSet<>(graph.dfs(names[0])));
                }
            }
        });

        check("random removals and weight updates keep model", () -> {
            Random random = new Random(1313L);
            Graph graph = new Graph(Graph.UNDIRECTED);
            String[] names = {"a", "b", "c", "d", "e", "f"};
            for (String name : names) {
                graph.addVertex(name);
            }
            java.util.Map<String, Long> model = new java.util.HashMap<>();
            for (int round = 0; round < 120; round++) {
                int first = random.nextInt(names.length);
                int second = random.nextInt(names.length);
                if (first == second) {
                    continue;
                }
                String u = names[first];
                String v = names[second];
                int action = random.nextInt(4);
                String key = KeyOrder.compare(u, v) < 0 ? u + "\0" + v : v + "\0" + u;
                if (action < 3) {
                    long weight = random.nextInt(21);
                    graph.addEdge(u, v, weight);
                    model.put(key, weight);
                } else if (model.containsKey(key)) {
                    graph.removeEdge(u, v);
                    model.remove(key);
                } else {
                    assertGraphError(() -> graph.removeEdge(u, v),
                            "edge '" + u + "' -> '" + v + "' not found.");
                }
                for (String name : names) {
                    List<Graph.Edge> expected = new ArrayList<>();
                    for (java.util.Map.Entry<String, Long> entry : model.entrySet()) {
                        String[] ends = entry.getKey().split("\0", -1);
                        if (ends[0].equals(name)) {
                            expected.add(new Graph.Edge(ends[1], entry.getValue()));
                        } else if (ends[1].equals(name)) {
                            expected.add(new Graph.Edge(ends[0], entry.getValue()));
                        }
                    }
                    expected.sort((left, right) -> KeyOrder.compare(left.neighbor(), right.neighbor()));
                    assertEquals(expected, graph.neighbors(name));
                }
                assertEquals(model.size(), graph.edgeCount());
            }
        });
    }

    private static void stressChecks() {
        check("dijkstra stress chain of 300 vertices", () -> {
            Graph graph = new Graph(Graph.UNDIRECTED);
            int count = 300;
            for (int index = 0; index < count - 1; index++) {
                graph.addEdge(String.format("v%03d", index), String.format("v%03d", index + 1), 2);
            }
            List<Graph.Distance> distances = graph.distances("v000");
            assertEquals((long) (count - 1) * 2, distances.get(distances.size() - 1).value());
            Graph.Path path = graph.shortestPath("v000", String.format("v%03d", count - 1));
            assertEquals((long) (count - 1) * 2, path.total());
            assertEquals(count, path.names().size());
        });

        check("deep chain dfs and bfs close to 1500 vertices", () -> {
            Graph graph = new Graph(Graph.DIRECTED);
            for (int index = 0; index < 1500; index++) {
                graph.addEdge(String.format("n%04d", index), String.format("n%04d", index + 1), 1);
            }
            assertEquals(1501, graph.bfs("n0000").size());
            assertEquals(1501, graph.dfs("n0000").size());
            assertEquals(1500L, graph.distances("n0000").get(1500).value());
        });
    }

    // -- source decoding ----------------------------------------------------

    private static void sourceChecks() {
        check("decode ascii passthrough", () ->
                assertEquals("addEdge a b 1\n", SourceReader.decode("addEdge a b 1\n".getBytes(StandardCharsets.UTF_8), "a")));

        check("decode drops one leading BOM", () ->
                assertEquals("vertices", SourceReader.decode(
                        new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'v', 'e', 'r', 't', 'i', 'c', 'e', 's'},
                        "a")));

        check("decode drops only one BOM", () ->
                assertEquals("\ufeffvertices", SourceReader.decode(
                        new byte[] {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                                (byte) 0xEF, (byte) 0xBB, (byte) 0xBF,
                                'v', 'e', 'r', 't', 'i', 'c', 'e', 's'}, "a")));

        check("decode keeps BOM inside text", () -> {
            byte[] data = {'a', (byte) 0xEF, (byte) 0xBB, (byte) 0xBF, 'b'};
            assertEquals("a\ufeffb", SourceReader.decode(data, "a"));
        });

        check("decode invalid UTF-8 reports byte offset", () -> {
            byte[] data = {'a', 'b', 'c', (byte) 0xFF, 'd'};
            try {
                SourceReader.decode(data, "script.graph");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'script.graph' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });

        check("decode invalid UTF-8 offset counts bytes", () -> {
            byte[] korean = "안".getBytes(StandardCharsets.UTF_8);
            byte[] data = new byte[korean.length + 1];
            System.arraycopy(korean, 0, data, 0, korean.length);
            data[korean.length] = (byte) 0x80;
            try {
                SourceReader.decode(data, "s");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s' is not valid UTF-8 (byte offset 3).", e.getMessage());
            }
        });

        check("decode rejects overlong and surrogate sequences", () -> {
            byte[][] cases = {
                    {(byte) 0xC0, (byte) 0xAF},
                    {(byte) 0xED, (byte) 0xA0, (byte) 0x80},
                    {(byte) 0xF5, (byte) 0x80, (byte) 0x80, (byte) 0x80},
                    {(byte) 0xE0, (byte) 0x80, (byte) 0x80}};
            for (byte[] data : cases) {
                try {
                    SourceReader.decode(data, "s");
                    throw new AssertionError("expected InputException");
                } catch (InputException expected) {
                    // rejected
                }
            }
        });

        check("decode truncated sequence at end", () -> {
            byte[] data = {'a', 'b', (byte) 0xE2, (byte) 0x82};
            try {
                SourceReader.decode(data, "s");
                throw new AssertionError("expected InputException");
            } catch (InputException e) {
                assertEquals("'s' is not valid UTF-8 (byte offset 2).", e.getMessage());
            }
        });

        check("splitLines LF", () -> assertEquals(List.of("a", "b"), SourceReader.splitLines("a\nb\n")));
        check("splitLines CRLF", () -> assertEquals(List.of("a", "b"), SourceReader.splitLines("a\r\nb")));
        check("splitLines bare CR", () -> assertEquals(List.of("a", "b"), SourceReader.splitLines("a\rb\r")));
        check("splitLines mixed", () -> assertEquals(List.of("a", "b", "c", "d"),
                SourceReader.splitLines("a\nb\r\nc\rd")));
        check("splitLines empty", () -> assertEquals(List.of(), SourceReader.splitLines("")));
        check("splitLines newlines only", () -> {
            assertEquals(List.of(""), SourceReader.splitLines("\n"));
            assertEquals(List.of("", ""), SourceReader.splitLines("\n\n"));
        });
        check("splitLines trailing terminator", () -> {
            assertEquals(List.of("a"), SourceReader.splitLines("a\n"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\r\n"));
            assertEquals(List.of("a"), SourceReader.splitLines("a\r"));
        });
    }

    // -- parser -------------------------------------------------------------

    private static void parserChecks() {
        check("parseWeight zero and leading zeros", () -> {
            assertEquals(0L, ScriptParser.parseWeight("0", 1, 1));
            assertEquals(7L, ScriptParser.parseWeight("0007", 1, 1));
        });

        check("parseWeight large values", () -> {
            assertEquals(9007199254740993L, ScriptParser.parseWeight("9007199254740993", 1, 1));
            assertEquals(Long.MAX_VALUE, ScriptParser.parseWeight(Long.toString(Long.MAX_VALUE), 1, 1));
        });

        check("parseWeight rejects negative and signs", () -> {
            assertScriptError(() -> ScriptParser.parseWeight("-1", 3, 9), 3, 9,
                    "invalid weight '-1': expected a non-negative integer.");
            assertScriptError(() -> ScriptParser.parseWeight("+5", 1, 1), 1, 1,
                    "invalid weight '+5': expected a non-negative integer.");
        });

        check("parseWeight rejects non-digits", () -> {
            for (String token : List.of("abc", "1.5", "1e3", "3x", "٣", "½")) {
                assertScriptError(() -> ScriptParser.parseWeight(token, 1, 1), 1, 1,
                        "invalid weight '" + token + "': expected a non-negative integer.");
            }
        });

        check("parseWeight rejects overflow", () -> {
            for (String token : List.of("9223372036854775808", "99999999999999999999")) {
                assertScriptError(() -> ScriptParser.parseWeight(token, 2, 4), 2, 4,
                        "invalid weight '" + token + "': exceeds 9223372036854775807.");
            }
            String longToken = "1" + "0".repeat(100);
            assertScriptError(() -> ScriptParser.parseWeight(longToken, 1, 1), 1, 1,
                    "invalid weight '" + longToken + "': exceeds 9223372036854775807.");
        });

        check("blank and comment lines parse to null", () -> {
            for (String text : List.of("", "   ", "\t\t", "  # comment", "#", "\t# x")) {
                assertEquals(null, ScriptParser.parseLine(text, 1));
            }
        });

        check("inline hash is part of token", () -> {
            Op op = ScriptParser.parseLine("addVertex a#b", 1);
            assertEquals(List.of("a#b"), op.args());
        });

        check("one argument commands", () -> {
            for (String command : List.of("addVertex", "neighbors", "degree", "bfs", "dfs", "distances")) {
                Op op = ScriptParser.parseLine(command + " word", 2);
                assertEquals(new Op(command, 2, 1, List.of("word"), 0L), op);
            }
        });

        check("two argument commands", () -> {
            for (String command : List.of("removeEdge", "hasEdge", "connected", "shortestPath")) {
                Op op = ScriptParser.parseLine(command + " left right", 3);
                assertEquals(new Op(command, 3, 1, List.of("left", "right"), 0L), op);
            }
        });

        check("zero argument commands", () -> {
            for (String command : List.of("vertices", "edges", "empty", "clear", "components", "dump")) {
                Op op = ScriptParser.parseLine(command, 4);
                assertEquals(new Op(command, 4, 1, List.of(), 0L), op);
            }
        });

        check("addEdge parses weight", () -> {
            Op op = ScriptParser.parseLine("addEdge a b 42", 1);
            assertEquals(new Op("addEdge", 1, 1, List.of("a", "b"), 42L), op);
            assertEquals(0L, ScriptParser.parseLine("addEdge a b 0", 1).weight());
            assertEquals(Long.MAX_VALUE,
                    ScriptParser.parseLine("addEdge a b " + Long.MAX_VALUE, 1).weight());
        });

        check("tabs and spaces separate tokens", () -> {
            Op op = ScriptParser.parseLine(" \t addEdge \t 안녕 \t b \t 3 ", 4);
            assertEquals("addEdge", op.kind());
            assertEquals(List.of("안녕", "b"), op.args());
            assertEquals(3L, op.weight());
            assertEquals(4, op.line());
        });

        check("command column with leading blanks", () -> {
            Op op = ScriptParser.parseLine("\t  bfs a", 1);
            assertEquals(4, op.column());
        });

        check("unknown command", () ->
                assertScriptError(() -> ScriptParser.parseLine("frobnicate a", 5), 5, 1,
                        "unknown command 'frobnicate'."));

        check("unknown command column counts code points", () ->
                assertScriptError(() -> ScriptParser.parseLine(" \t안녕 x", 1), 1, 3,
                        "unknown command '안녕'."));

        check("missing one argument reports column after command", () -> {
            for (String command : List.of("addVertex", "neighbors", "degree", "bfs", "dfs", "distances")) {
                assertScriptError(() -> ScriptParser.parseLine("  " + command, 2), 2,
                        3 + command.length(), command + " requires an argument.");
            }
        });

        check("missing arguments for two-argument commands", () -> {
            for (String command : List.of("removeEdge", "hasEdge", "connected", "shortestPath")) {
                for (String line : List.of(command, command + " a")) {
                    assertScriptError(() -> ScriptParser.parseLine(line, 1), 1,
                            command.length() + 1, command + " requires 2 arguments.");
                }
            }
        });

        check("missing arguments for addEdge", () -> {
            for (String line : List.of("addEdge", "addEdge a", "addEdge a b")) {
                assertScriptError(() -> ScriptParser.parseLine(line, 1), 1, 8,
                        "addEdge requires 3 arguments.");
            }
        });

        check("extra argument points at extra token", () ->
                assertScriptError(() -> ScriptParser.parseLine("connected cat dog bird", 7), 7, 19,
                        "unexpected argument 'bird'."));

        check("extra argument on addEdge reported before weight check", () ->
                assertScriptError(() -> ScriptParser.parseLine("addEdge a b nope c", 1), 1, 18,
                        "unexpected argument 'c'."));

        check("extra argument column with code points", () ->
                assertScriptError(() -> ScriptParser.parseLine("vertices 안녕", 1), 1, 10,
                        "unexpected argument '안녕'."));

        check("zero argument command rejects argument", () ->
                assertScriptError(() -> ScriptParser.parseLine("empty true", 1), 1, 7,
                        "unexpected argument 'true'."));

        check("invalid weight points at weight column", () ->
                assertScriptError(() -> ScriptParser.parseLine("addEdge a b -1", 1), 1, 13,
                        "invalid weight '-1': expected a non-negative integer."));

        check("invalid weight column counts code points", () ->
                assertScriptError(() -> ScriptParser.parseLine("addEdge 안녕 b abc", 2), 2, 14,
                        "invalid weight 'abc': expected a non-negative integer."));

        check("weight overflow points at weight column", () ->
                assertScriptError(() -> ScriptParser.parseLine("  addEdge a b 9223372036854775808", 1),
                        1, 15,
                        "invalid weight '9223372036854775808': exceeds 9223372036854775807."));

        check("other commands do not validate arguments as weights", () -> {
            Op op = ScriptParser.parseLine("addVertex -1", 1);
            assertEquals(List.of("-1"), op.args());
        });

        check("parse keeps lines in order", () -> {
            List<Op> ops = ScriptParser.parse(SourceReader.splitLines(
                    "# comment\n\naddEdge a b 1\n  addVertex c\nbfs a\n\tdump\n"));
            List<String> kinds = new ArrayList<>();
            List<Integer> lineNumbers = new ArrayList<>();
            for (Op op : ops) {
                kinds.add(op.kind());
                lineNumbers.add(op.line());
            }
            assertEquals(List.of("addEdge", "addVertex", "bfs", "dump"), kinds);
            assertEquals(List.of(3, 4, 5, 6), lineNumbers);
        });

        check("first parse error stops parse", () ->
                assertScriptError(() -> ScriptParser.parse(SourceReader.splitLines(
                        "addVertex a\nbogus\naddVertex b\noops\n")), 2, 1,
                        "unknown command 'bogus'."));

        check("weight syntax error beats later runtime error", () ->
                assertScriptError(() -> ScriptParser.parse(SourceReader.splitLines(
                        "removeEdge x y\naddEdge a b -5\n")), 2, 13,
                        "invalid weight '-5': expected a non-negative integer."));

        check("empty script parses to no ops", () ->
                assertEquals(List.of(), ScriptParser.parse(List.of())));
    }

    // -- engine -------------------------------------------------------------

    private static void engineChecks() {
        check("basic script output", () -> {
            String script = String.join("\n",
                    "addVertex a", "addEdge a b 4", "addEdge a c 1", "addEdge b c 2",
                    "neighbors a", "degree c", "vertices", "edges", "hasEdge a c", "hasEdge c a",
                    "bfs a", "dfs a", "connected b c", "components", "distances a",
                    "shortestPath a c", "dump");
            String expected = String.join("\n",
                    "[b(4), c(1)]", "2", "3", "3", "true", "true", "[a, b, c]", "[a, b, c]",
                    "true", "[[a, b, c]]", "[a=0, b=3, c=1]", "[a, c] = 1",
                    "a: [b(4), c(1)]", "b: [a(4), c(2)]", "c: [a(1), b(2)]", "");
            assertEquals(expected, runScript(script).output());
        });

        check("empty graph queries", () -> {
            RunResult result = runScript(String.join("\n",
                    "empty", "vertices", "edges", "components", "dump"));
            assertEquals("true\n0\n0\n[]\n", result.output());
        });

        check("directed output differs", () -> {
            RunResult result = runScript(String.join("\n",
                    "addEdge a b 4", "addEdge c a 1", "hasEdge a b", "hasEdge b a",
                    "neighbors a", "degree a", "bfs a", "components", "distances a"),
                    Graph.DIRECTED);
            assertEquals(String.join("\n",
                    "true", "false", "[b(4)]", "1", "[a, b]", "[[a, b, c]]",
                    "[a=0, b=4, c=inf]", ""), result.output());
        });

        check("clear and reuse", () -> {
            RunResult result = runScript(String.join("\n",
                    "addEdge a b 1", "vertices", "clear", "vertices", "edges", "empty",
                    "addEdge x y 2", "vertices"));
            assertEquals("2\n0\n0\ntrue\n2\n", result.output());
        });

        check("unicode names in output", () -> {
            RunResult result = runScript(String.join("\n",
                    "addEdge 안녕 👋 5", "addEdge 안녕 가 2", "neighbors 안녕", "bfs 안녕",
                    "shortestPath 가 👋", "dump"));
            assertEquals(String.join("\n",
                    "[가(2), 👋(5)]", "[안녕, 가, 👋]", "[가, 안녕, 👋] = 7",
                    "가: [안녕(2)]", "안녕: [가(2), 👋(5)]", "👋: [안녕(5)]", ""), result.output());
        });

        check("NUL in vertex name survives output", () -> {
            RunResult result = runScript("addEdge a\0b c 1\nneighbors a\0b\ndump\n");
            assertEquals("[c(1)]\na\0b: [c(1)]\nc: [a\0b(1)]\n", result.output());
        });

        check("stats counters", () -> {
            RunResult result = runScript(String.join("\n",
                    "addVertex a", "addEdge a b 4", "addEdge a c 1", "addEdge b c 2",
                    "neighbors a", "degree c", "vertices", "edges", "hasEdge a c", "hasEdge c a",
                    "bfs a", "dfs a", "connected b c", "components", "distances a",
                    "shortestPath a c", "dump"));
            assertEquals(Graph.UNDIRECTED, result.variant());
            assertEquals(3, result.vertices());
            assertEquals(3, result.peakVertices());
            assertEquals(3, result.edges());
            assertEquals(3, result.peakEdges());
            assertEquals(17, result.operations());
            assertEquals(4L, result.adds());
            assertEquals(0L, result.removes());
            assertEquals(6L, result.lookups());
            assertEquals(4L, result.traversals());
            assertEquals(2L, result.dijkstraRuns());
            assertEquals(12L, result.relaxations());
            assertEquals(8L, result.heapPushes());
            assertEquals(8L, result.heapPops());
            assertEquals(List.of("a", "b", "c"), result.vertexNames());
        });

        check("peak counters keep maximum", () -> {
            RunResult result = runScript(String.join("\n",
                    "addEdge a b 1", "addEdge b c 1", "addEdge c d 1", "removeEdge b c",
                    "clear", "addEdge x y 2"));
            assertEquals(2, result.vertices());
            assertEquals(4, result.peakVertices());
            assertEquals(1, result.edges());
            assertEquals(3, result.peakEdges());
            assertEquals(4L, result.adds());
            assertEquals(1L, result.removes());
            assertEquals(6, result.operations());
        });

        check("removeEdge lowers edges and counts removes", () -> {
            RunResult result = runScript("addEdge a b 1\nremoveEdge b a\nedges\nvertices\n");
            assertEquals("0\n2\n", result.output());
            assertEquals(1L, result.removes());
            assertEquals(1, result.peakEdges());
        });

        check("directed peak and edges", () -> {
            RunResult result = runScript(
                    "addEdge a b 1\naddEdge b a 2\naddEdge a c 3\nremoveEdge a b\nedges\n",
                    Graph.DIRECTED);
            assertEquals("2\n", result.output());
            assertEquals(2, result.edges());
            assertEquals(3, result.peakEdges());
        });

        check("zero weight distances", () -> {
            RunResult result = runScript("addEdge a b 0\naddEdge b c 0\ndistances a\nshortestPath a c\n");
            assertEquals("[a=0, b=0, c=0]\n[a, b, c] = 0\n", result.output());
        });

        check("disconnected distances show inf", () -> {
            RunResult result = runScript("addEdge a b 2\naddVertex z\ndistances a\n");
            assertEquals("[a=0, b=2, z=inf]\n", result.output());
        });

        check("duplicate vertex runtime error", () ->
                assertScriptError(() -> runScript("addVertex a\n  addVertex a\n"), 2, 3,
                        "vertex 'a' already exists."));

        check("self loop runtime error", () ->
                assertScriptError(() -> runScript("addEdge a a 1\n"), 1, 1,
                        "self-loop on 'a' is not allowed."));

        check("missing edge remove runtime error", () -> {
            assertScriptError(() -> runScript("addEdge a b 1\nremoveEdge b c\n"), 2, 1,
                    "edge 'b' -> 'c' not found.");
            assertScriptError(() -> runScript("removeEdge x y\n"), 1, 1,
                    "edge 'x' -> 'y' not found.");
        });

        check("missing vertex errors", () -> {
            assertScriptError(() -> runScript("neighbors ghost\n"), 1, 1,
                    "vertex 'ghost' not found.");
            assertScriptError(() -> runScript("degree ghost\n"), 1, 1,
                    "vertex 'ghost' not found.");
            assertScriptError(() -> runScript("bfs ghost\n"), 1, 1, "vertex 'ghost' not found.");
            assertScriptError(() -> runScript("dfs ghost\n"), 1, 1, "vertex 'ghost' not found.");
            assertScriptError(() -> runScript("distances ghost\n"), 1, 1,
                    "vertex 'ghost' not found.");
        });

        check("connected missing vertices", () -> {
            assertScriptError(() -> runScript("addVertex a\nconnected a b\n"), 2, 1,
                    "vertex 'b' not found.");
            assertScriptError(() -> runScript("addVertex a\nconnected b a\n"), 2, 1,
                    "vertex 'b' not found.");
        });

        check("shortestPath missing end", () ->
                assertScriptError(() -> runScript("addVertex a\nshortestPath a b\n"), 2, 1,
                        "vertex 'b' not found."));

        check("unreachable shortest path", () ->
                assertScriptError(() -> runScript("addEdge a b 1\naddVertex z\nshortestPath a z\n"),
                        3, 1, "no path from 'a' to 'z'."));

        check("directed unreachable shortest path", () ->
                assertScriptError(() -> runScript("addEdge a b 1\nshortestPath b a\n",
                        Graph.DIRECTED), 2, 1, "no path from 'b' to 'a'."));

        check("overflow error with position and names", () ->
                assertScriptError(() -> runScript(String.join("\n",
                        "addEdge a b " + Long.MAX_VALUE, "addEdge b c 1", "  distances a"), Graph.DIRECTED),
                        3, 3, "distance overflow on edge 'b' -> 'c'."));

        check("failed run returns no partial output", () -> {
            List<Op> ops = parse("vertices\naddVertex a\nvertices\nneighbors ghost\n");
            try {
                Engine.execute(ops, Graph.UNDIRECTED);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException expected) {
                // expected
            }
        });

        check("syntax error wins over earlier runtime failure", () -> {
            try {
                List<Op> ops = parse("neighbors ghost\naddEdge a b -1");
                Engine.execute(ops, Graph.UNDIRECTED);
                throw new AssertionError("expected ScriptException");
            } catch (ScriptException e) {
                assertEquals(2, e.line());
                assertEquals("invalid weight '-1': expected a non-negative integer.", e.getMessage());
            }
        });

        check("runtime error column with leading blanks", () ->
                assertScriptError(() -> runScript("\t  removeEdge a b\n"), 1, 4,
                        "edge 'a' -> 'b' not found."));

        check("unicode error message keeps name", () ->
                assertScriptError(() -> runScript("neighbors 안녕\n"), 1, 1,
                        "vertex '안녕' not found."));
    }

    private static void formatChecks() {
        check("formatNames", () -> {
            assertEquals("[]", Engine.formatNames(List.of()));
            assertEquals("[a]", Engine.formatNames(List.of("a")));
            assertEquals("[a, b]", Engine.formatNames(List.of("a", "b")));
        });
        check("formatNeighbors", () -> {
            assertEquals("[]", Engine.formatNeighbors(edges()));
            assertEquals("[a(0), b(12)]", Engine.formatNeighbors(edges("a", 0, "b", 12)));
        });
        check("formatComponents", () -> {
            assertEquals("[]", Engine.formatComponents(List.of()));
            assertEquals("[[a, b], [c]]",
                    Engine.formatComponents(List.of(List.of("a", "b"), List.of("c"))));
        });
        check("formatDistances", () ->
                assertEquals("[a=0, b=inf]", Engine.formatDistances(distances("a", 0, "b", null))));
        check("formatPath", () ->
                assertEquals("[a, b] = 5", Engine.formatPath(new Graph.Path(List.of("a", "b"), 5))));
    }

    // -- reports ------------------------------------------------------------

    private static void reportChecks() {
        check("jsonQuote plain and escapes", () -> {
            assertEquals("\"abc\"", Report.jsonQuote("abc"));
            assertEquals("\"a\\\"b\\\\c\"", Report.jsonQuote("a\"b\\c"));
            assertEquals("\"\\n\\r\\t\\b\\f\\u0001\\u001f\"", Report.jsonQuote("\n\r\t\b\f\u0001\u001f"));
            assertEquals("\"a\\u0000b\"", Report.jsonQuote("a\0b"));
            assertEquals("\"안녕 👋\"", Report.jsonQuote("안녕 👋"));
        });

        check("stats row order and padding", () -> {
            RunResult result = runScript("addEdge b a 2\naddVertex c\nvertices\nbfs a\n");
            String expected = row("variant", "undirected")
                    + row("vertices", "3")
                    + row("peakVertices", "3")
                    + row("edges", "1")
                    + row("peakEdges", "1")
                    + row("operations", "4")
                    + row("adds", "2")
                    + row("removes", "0")
                    + row("lookups", "1")
                    + row("traversals", "1")
                    + row("dijkstraRuns", "0")
                    + row("relaxations", "0")
                    + row("heapPushes", "0")
                    + row("heapPops", "0")
                    + row("vertexNames", "[a, b, c]");
            assertEquals(expected, Report.renderStats(result));
        });

        check("stats has fifteen rows", () -> {
            String stats = Report.renderStats(runScript(""));
            assertEquals(15L, stats.chars().filter(c -> c == '\n').count());
            assertTrue(stats.endsWith("vertexNames           []\n"),
                    "last row should be empty vertexNames");
        });

        check("directed variant row", () ->
                assertTrue(Report.renderStats(runScript("", Graph.DIRECTED))
                        .contains("variant               directed\n"), "variant row"));

        check("json report key order and values", () -> {
            RunResult result = runScript("addEdge a b 3\nshortestPath a b\n");
            String expected = String.join("\n",
                    "{",
                    "  \"variant\": \"undirected\",",
                    "  \"vertices\": 2,",
                    "  \"peakVertices\": 2,",
                    "  \"edges\": 1,",
                    "  \"peakEdges\": 1,",
                    "  \"operations\": 2,",
                    "  \"adds\": 1,",
                    "  \"removes\": 0,",
                    "  \"lookups\": 0,",
                    "  \"traversals\": 0,",
                    "  \"dijkstraRuns\": 1,",
                    "  \"relaxations\": 2,",
                    "  \"heapPushes\": 2,",
                    "  \"heapPops\": 2,",
                    "  \"vertexNames\": [\"a\", \"b\"]",
                    "}") + "\n";
            assertEquals(expected, Report.renderJson(result));
        });

        check("json report with quoted unicode names", () -> {
            RunResult result = runScript("addEdge a b 1\naddEdge 안녕 \"q\" 2\nvertices\n");
            String report = Report.renderJson(result);
            assertTrue(report.contains("\"vertexNames\": [\"\\\"q\\\"\", \"a\", \"b\", \"안녕\"]"),
                    "quoted unicode names in order");
        });

        check("empty directed json report", () -> {
            String report = Report.renderJson(runScript("", Graph.DIRECTED));
            assertTrue(report.contains("  \"variant\": \"directed\",\n"), "directed variant");
            assertTrue(report.contains("  \"vertexNames\": []\n"), "empty vertexNames");
            assertTrue(report.endsWith("}\n"), "ends with newline");
        });

        check("non-ASCII names stay readable", () -> {
            String report = Report.renderJson(runScript("addVertex 안녕\naddVertex 👋\n"));
            assertTrue(report.contains("\"vertexNames\": [\"안녕\", \"👋\"]"), "readable names");
        });

        check("control characters escaped in JSON names", () -> {
            String report = Report.renderJson(runScript("addVertex a\u0001b\n"));
            assertTrue(report.contains("a\\u0001b"), "control character escaped");
        });
    }

    private static String row(String key, String value) {
        StringBuilder out = new StringBuilder(key);
        for (int index = key.length(); index < Report.KEY_WIDTH; index++) {
            out.append(' ');
        }
        return out.append("  ").append(value).append('\n').toString();
    }

    // -- CLI ----------------------------------------------------------------

    private static void cliUsageChecks() {
        check("parse defaults", () -> {
            Cli.Options options = Cli.parseArgs(new String[0]);
            assertEquals("-", options.file());
            assertEquals("undirected", options.variant());
            assertFalse(options.asJson(), "json off");
            assertFalse(options.asStats(), "stats off");
            assertFalse(options.wantHelp(), "help off");
        });

        check("parse variant forms", () -> {
            assertEquals("directed", Cli.parseArgs(new String[] {"--variant", "directed"}).variant());
            assertEquals("directed", Cli.parseArgs(new String[] {"-v", "directed"}).variant());
            assertEquals("directed", Cli.parseArgs(new String[] {"--variant=directed"}).variant());
            Cli.Options options = Cli.parseArgs(new String[] {"file.graph", "-v", "directed"});
            assertEquals("file.graph", options.file());
            assertEquals("directed", options.variant());
        });

        check("variant missing value", () -> {
            for (String flag : List.of("--variant", "-v")) {
                assertUsageError(() -> Cli.parseArgs(new String[] {flag}),
                        "option '" + flag + "' requires a value.");
            }
        });

        check("invalid variant", () ->
                assertUsageError(() -> Cli.parseArgs(new String[] {"--variant", "mixed"}),
                        "invalid variant 'mixed': expected 'undirected' or 'directed'."));

        check("invalid variant allows help", () ->
                assertTrue(Cli.parseArgs(new String[] {"--variant", "mixed", "--help"}).wantHelp(),
                        "help wins"));

        check("options after file and double dash", () -> {
            Cli.Options options = Cli.parseArgs(new String[] {"script.graph", "--stats"});
            assertEquals("script.graph", options.file());
            assertTrue(options.asStats(), "stats on");
            Cli.Options afterDash = Cli.parseArgs(new String[] {"--", "--stats"});
            assertEquals("--stats", afterDash.file());
            assertFalse(afterDash.asStats(), "stats off after --");
        });

        check("dash means stdin", () ->
                assertEquals("-", Cli.parseArgs(new String[] {"-"}).file()));

        check("help skips file count validation", () ->
                assertTrue(Cli.parseArgs(new String[] {"a", "b", "--help"}).wantHelp(), "help"));

        check("unknown option raises even with help", () ->
                assertUsageError(() -> Cli.parseArgs(new String[] {"--help", "--bogus"}),
                        "unknown option '--bogus'."));

        check("json and stats flags", () -> {
            assertTrue(Cli.parseArgs(new String[] {"--json"}).asJson(), "json on");
            assertTrue(Cli.parseArgs(new String[] {"--stats"}).asStats(), "stats on");
        });

        check("unknown options", () -> {
            assertUsageError(() -> Cli.parseArgs(new String[] {"--bogus"}),
                    "unknown option '--bogus'.");
            assertUsageError(() -> Cli.parseArgs(new String[] {"-x"}), "unknown option '-x'.");
        });

        check("too many files", () ->
                assertUsageError(() -> Cli.parseArgs(new String[] {"a.graph", "b.graph", "c.graph"}),
                        "expected at most one input file, got 3."));

        check("json and stats conflict", () ->
                assertUsageError(() -> Cli.parseArgs(new String[] {"--json", "--stats"}),
                        "options '--json' and '--stats' cannot be used together."));
    }

    private static void assertUsageError(Check body, String message) {
        try {
            body.run();
        } catch (Cli.UsageException e) {
            if (!message.equals(e.getMessage())) {
                throw new AssertionError("expected <" + message + "> but was <" + e.getMessage() + ">");
            }
            return;
        } catch (Throwable thrown) {
            throw new AssertionError("expected UsageException but got " + thrown);
        }
        throw new AssertionError("expected UsageException to be thrown");
    }

    private static void cliRunChecks() {
        check("help exits zero", () -> {
            CliResult result = cli("--help");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
            assertEquals("", result.err());
        });

        check("short help", () -> {
            CliResult result = cli("-h");
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals(Cli.USAGE, result.out());
        });

        check("usage error message", () -> {
            CliResult result = cli("--bogus");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: unknown option '--bogus'.\n"
                    + "Try 'graphops --help' for more information.\n", result.err());
        });

        check("invalid variant usage error", () -> {
            CliResult result = cli("--variant", "mixed");
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: invalid variant 'mixed': expected 'undirected' or 'directed'.\n"
                    + "Try 'graphops --help' for more information.\n", result.err());
        });

        check("stdin script", () -> {
            CliResult result = cli(new String[0], "addEdge a b 2\nshortestPath a b\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[a, b] = 2\n", result.out());
            assertEquals("", result.err());
        });

        check("dash reads stdin", () -> {
            CliResult result = cli(new String[] {"-"}, "addEdge a b 1\nvertices\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("2\n", result.out());
        });

        check("file script", () -> {
            Path path = write("s.graph", "addEdge a b 3\nneighbors a\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("[b(3)]\n", result.out());
            assertEquals("", result.err());
        });

        check("directed variant flag", () -> {
            Path path = write("directed.graph", "addEdge a b 3\nhasEdge b a\n".getBytes(StandardCharsets.UTF_8));
            CliResult directed = cli("--variant", "directed", path.toString());
            assertEquals(Cli.EXIT_OK, directed.status());
            assertEquals("false\n", directed.out());
            CliResult undirected = cli(path.toString());
            assertEquals(Cli.EXIT_OK, undirected.status());
            assertEquals("true\n", undirected.out());
        });

        check("file with BOM and CRLF", () -> {
            byte[] data = {(byte) 0xEF, (byte) 0xBB, (byte) 0xBF};
            byte[] rest = "addEdge a b 1\r\nhasEdge a b\r".getBytes(StandardCharsets.UTF_8);
            byte[] all = new byte[data.length + rest.length];
            System.arraycopy(data, 0, all, 0, data.length);
            System.arraycopy(rest, 0, all, data.length, rest.length);
            Path path = write("bom.graph", all);
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("true\n", result.out());
        });

        check("file with bare CR", () -> {
            Path path = write("cr.graph", "addEdge a b 1\raddEdge b c 1\redges\r".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("2\n", result.out());
        });

        check("stats flag", () -> {
            CliResult result = cli(new String[] {"--stats"}, "addEdge a b 1\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().contains("variant               undirected\n"), "variant row");
            assertTrue(result.out().contains("vertices              2\n"), "vertices row");
            assertTrue(result.out().contains("vertexNames           [a, b]\n"), "names row");
        });

        check("json flag", () -> {
            CliResult result = cli(new String[] {"--json"}, "addEdge a b 1\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertTrue(result.out().startsWith("{\n"), "starts with brace");
            assertTrue(result.out().contains("  \"vertexNames\": [\"a\", \"b\"]\n"), "names");
        });

        check("script syntax error exits two", () -> {
            CliResult result = cli(new String[0], "addEdge a b 1\nbogus x\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n", result.err());
        });

        check("negative weight syntax error", () -> {
            CliResult result = cli(new String[0], "addEdge a b -2\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 1, column 13: invalid weight '-2': "
                    + "expected a non-negative integer.\n", result.err());
        });

        check("runtime error exits two with no output", () -> {
            CliResult result = cli(new String[0], "vertices\nremoveEdge a b\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("", result.out());
            assertEquals("Error: <stdin>: line 2, column 1: edge 'a' -> 'b' not found.\n", result.err());
        });

        check("syntax error wins over earlier runtime error", () -> {
            CliResult result = cli(new String[0], "neighbors ghost\nwhat\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertTrue(result.err().contains("line 2, column 1: unknown command 'what'."), "syntax error");
        });

        check("syntax error in named file", () -> {
            Path path = write("bad.graph", "addEdge a b 1\n  addEdge a b\n".getBytes(StandardCharsets.UTF_8));
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_ERROR, result.status());
            assertEquals("Error: " + path + ": line 2, column 10: addEdge requires 3 arguments.\n",
                    result.err());
        });

        check("empty script succeeds with no output", () -> {
            CliResult result = cli(new String[0], new byte[0]);
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });

        check("comment-only script succeeds", () -> {
            CliResult result = cli(new String[0], "# just a comment\n\n".getBytes(StandardCharsets.UTF_8));
            assertEquals(Cli.EXIT_OK, result.status());
            assertEquals("", result.out());
            assertEquals("", result.err());
        });
    }

    private static void cliInputChecks() {
        check("missing file exits three", () -> {
            Path missing = tempDir.resolve("nope.graph");
            CliResult result = cli(missing.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: cannot read '" + missing + "': No such file or directory\n",
                    result.err());
        });

        check("directory exits three", () -> {
            CliResult result = cli(tempDir.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertTrue(result.err().startsWith("Error: cannot read '" + tempDir + "': "),
                    "directory error message");
        });

        check("invalid UTF-8 exits three", () -> {
            byte[] data = {'a', 'd', 'd', 'V', 'e', 'r', 't', 'e', 'x', ' ', 'a', (byte) 0xFF, '\n'};
            Path path = write("bad-utf8.graph", data);
            CliResult result = cli(path.toString());
            assertEquals(Cli.EXIT_INPUT, result.status());
            assertEquals("", result.out());
            assertEquals("Error: '" + path + "' is not valid UTF-8 (byte offset 11).\n",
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
