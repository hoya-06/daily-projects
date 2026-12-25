"""Tests for running parsed scripts: output, counters and runtime errors."""

from __future__ import annotations

import unittest

from graphops.engine import (
    execute,
    format_components,
    format_distances,
    format_names,
    format_neighbors,
    format_path,
)
from graphops.errors import ScriptError
from graphops.script import Op, Source, parse_script


def run(script: str, variant: str = "undirected"):
    return execute(parse_script(Source("test.graph", script.splitlines())), variant)


def run_ops(ops, variant: str = "undirected"):
    return execute(ops, variant)


class OutputTests(unittest.TestCase):
    def test_basic_script_output(self) -> None:
        script = "\n".join(
            [
                "addVertex a",
                "addEdge a b 4",
                "addEdge a c 1",
                "addEdge b c 2",
                "neighbors a",
                "degree c",
                "vertices",
                "edges",
                "hasEdge a c",
                "hasEdge c a",
                "bfs a",
                "dfs a",
                "connected b c",
                "components",
                "distances a",
                "shortestPath a c",
                "dump",
            ]
        )
        result = run(script)
        self.assertEqual(
            result.output,
            "\n".join(
                [
                    "[b(4), c(1)]",
                    "2",
                    "3",
                    "3",
                    "true",
                    "true",
                    "[a, b, c]",
                    "[a, b, c]",
                    "true",
                    "[[a, b, c]]",
                    "[a=0, b=3, c=1]",
                    "[a, c] = 1",
                    "a: [b(4), c(1)]",
                    "b: [a(4), c(2)]",
                    "c: [a(1), b(2)]",
                    "",
                ]
            ),
        )

    def test_empty_graph_queries(self) -> None:
        result = run("\n".join(["empty", "vertices", "edges", "components", "dump"]))
        self.assertEqual(result.output, "true\n0\n0\n[]\n")

    def test_directed_output_differs(self) -> None:
        script = "\n".join(
            [
                "addEdge a b 4",
                "addEdge c a 1",
                "hasEdge a b",
                "hasEdge b a",
                "neighbors a",
                "degree a",
                "bfs a",
                "components",
                "distances a",
            ]
        )
        result = run(script, "directed")
        self.assertEqual(
            result.output,
            "\n".join(
                [
                    "true",
                    "false",
                    "[b(4)]",
                    "1",
                    "[a, b]",
                    "[[a, b, c]]",
                    "[a=0, b=4, c=inf]",
                    "",
                ]
            ),
        )

    def test_clear_and_reuse(self) -> None:
        script = "\n".join(
            [
                "addEdge a b 1",
                "vertices",
                "clear",
                "vertices",
                "edges",
                "empty",
                "addEdge x y 2",
                "vertices",
            ]
        )
        self.assertEqual(run(script).output, "2\n0\n0\ntrue\n2\n")

    def test_unicode_names_in_output(self) -> None:
        script = "\n".join(
            [
                "addEdge 안녕 👋 5",
                "addEdge 안녕 가 2",
                "neighbors 안녕",
                "bfs 안녕",
                "shortestPath 가 👋",
                "dump",
            ]
        )
        self.assertEqual(
            run(script).output,
            "\n".join(
                [
                    "[가(2), 👋(5)]",
                    "[안녕, 가, 👋]",
                    "[가, 안녕, 👋] = 7",
                    "가: [안녕(2)]",
                    "안녕: [가(2), 👋(5)]",
                    "👋: [안녕(5)]",
                    "",
                ]
            ),
        )

    def test_nul_in_vertex_name_survives_output(self) -> None:
        result = run("addEdge a\x00b c 1\nneighbors a\x00b\ndump\n")
        self.assertEqual(result.output, "[c(1)]\na\x00b: [c(1)]\nc: [a\x00b(1)]\n")

    def test_stats_counters(self) -> None:
        script = "\n".join(
            [
                "addVertex a",
                "addEdge a b 4",
                "addEdge a c 1",
                "addEdge b c 2",
                "neighbors a",
                "degree c",
                "vertices",
                "edges",
                "hasEdge a c",
                "hasEdge c a",
                "bfs a",
                "dfs a",
                "connected b c",
                "components",
                "distances a",
                "shortestPath a c",
                "dump",
            ]
        )
        result = run(script)
        self.assertEqual(result.variant, "undirected")
        self.assertEqual(result.vertices, 3)
        self.assertEqual(result.peak_vertices, 3)
        self.assertEqual(result.edges, 3)
        self.assertEqual(result.peak_edges, 3)
        self.assertEqual(result.operations, 17)
        self.assertEqual(result.adds, 4)
        self.assertEqual(result.removes, 0)
        self.assertEqual(result.lookups, 6)
        self.assertEqual(result.traversals, 4)
        self.assertEqual(result.dijkstra_runs, 2)
        self.assertEqual(result.relaxations, 12)
        self.assertEqual(result.heap_pushes, 8)
        self.assertEqual(result.heap_pops, 8)
        self.assertEqual(result.vertex_names, ["a", "b", "c"])

    def test_peak_counters_keep_maximum(self) -> None:
        script = "\n".join(
            [
                "addEdge a b 1",
                "addEdge b c 1",
                "addEdge c d 1",
                "removeEdge b c",
                "clear",
                "addEdge x y 2",
            ]
        )
        result = run(script)
        self.assertEqual(result.vertices, 2)
        self.assertEqual(result.peak_vertices, 4)
        self.assertEqual(result.edges, 1)
        self.assertEqual(result.peak_edges, 3)
        self.assertEqual(result.adds, 4)
        self.assertEqual(result.removes, 1)
        self.assertEqual(result.operations, 6)

    def test_remove_edge_lowers_edges_and_counts_removes(self) -> None:
        result = run("addEdge a b 1\nremoveEdge b a\nedges\nvertices\n")
        self.assertEqual(result.output, "0\n2\n")
        self.assertEqual(result.removes, 1)
        self.assertEqual(result.peak_edges, 1)

    def test_directed_peak_and_edges(self) -> None:
        script = "addEdge a b 1\naddEdge b a 2\naddEdge a c 3\nremoveEdge a b\nedges\n"
        result = run(script, "directed")
        self.assertEqual(result.output, "2\n")
        self.assertEqual(result.edges, 2)
        self.assertEqual(result.peak_edges, 3)

    def test_zero_weight_distances(self) -> None:
        result = run("addEdge a b 0\naddEdge b c 0\ndistances a\nshortestPath a c\n")
        self.assertEqual(result.output, "[a=0, b=0, c=0]\n[a, b, c] = 0\n")

    def test_disconnected_distances_show_inf(self) -> None:
        result = run("addEdge a b 2\naddVertex z\ndistances a\n")
        self.assertEqual(result.output, "[a=0, b=2, z=inf]\n")


class RuntimeErrorTests(unittest.TestCase):
    def assertScriptError(self, script: str, line: int, column: int, message: str, variant: str = "undirected"):
        with self.assertRaises(ScriptError) as caught:
            run(script, variant)
        error = caught.exception
        self.assertEqual((error.line, error.column, error.message), (line, column, message))

    def test_duplicate_vertex(self) -> None:
        self.assertScriptError("addVertex a\n  addVertex a\n", 2, 3, "vertex 'a' already exists.")

    def test_self_loop(self) -> None:
        self.assertScriptError("addEdge a a 1\n", 1, 1, "self-loop on 'a' is not allowed.")

    def test_missing_edge_remove(self) -> None:
        self.assertScriptError("addEdge a b 1\nremoveEdge b c\n", 2, 1, "edge 'b' -> 'c' not found.")
        self.assertScriptError("removeEdge x y\n", 1, 1, "edge 'x' -> 'y' not found.")

    def test_missing_vertex_neighbors(self) -> None:
        self.assertScriptError("neighbors ghost\n", 1, 1, "vertex 'ghost' not found.")

    def test_missing_vertex_degree(self) -> None:
        self.assertScriptError("degree ghost\n", 1, 1, "vertex 'ghost' not found.")

    def test_missing_start_traversals(self) -> None:
        self.assertScriptError("bfs ghost\n", 1, 1, "vertex 'ghost' not found.")
        self.assertScriptError("dfs ghost\n", 1, 1, "vertex 'ghost' not found.")
        self.assertScriptError("distances ghost\n", 1, 1, "vertex 'ghost' not found.")

    def test_connected_missing_vertices(self) -> None:
        self.assertScriptError("addVertex a\nconnected a b\n", 2, 1, "vertex 'b' not found.")
        self.assertScriptError("addVertex a\nconnected b a\n", 2, 1, "vertex 'b' not found.")

    def test_shortest_path_missing_end(self) -> None:
        self.assertScriptError("addVertex a\nshortestPath a b\n", 2, 1, "vertex 'b' not found.")

    def test_unreachable_shortest_path(self) -> None:
        self.assertScriptError(
            "addEdge a b 1\naddVertex z\nshortestPath a z\n",
            3,
            1,
            "no path from 'a' to 'z'.",
        )

    def test_directed_unreachable_shortest_path(self) -> None:
        self.assertScriptError(
            "addEdge a b 1\nshortestPath b a\n",
            2,
            1,
            "no path from 'b' to 'a'.",
            "directed",
        )

    def test_overflow_error_with_position_and_names(self) -> None:
        self.assertScriptError(
            "addEdge a b 9223372036854775807\naddEdge b c 1\n  distances a\n",
            3,
            3,
            "distance overflow on edge 'b' -> 'c'.",
            "directed",
        )

    def test_failed_run_prints_no_partial_output(self) -> None:
        ops = parse_script(
            Source("s", ["vertices", "addVertex a", "vertices", "neighbors ghost"])
        )
        with self.assertRaises(ScriptError):
            execute(ops)

    def test_syntax_error_wins_over_earlier_runtime_failure(self) -> None:
        source = Source("s", ["neighbors ghost", "addEdge a b -1"])
        with self.assertRaises(ScriptError) as caught:
            ops = parse_script(source)
            execute(ops)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(
            caught.exception.message,
            "invalid weight '-1': expected a non-negative integer.",
        )

    def test_runtime_error_at_command_column_with_leading_blanks(self) -> None:
        self.assertScriptError("\t  removeEdge a b\n", 1, 4, "edge 'a' -> 'b' not found.")

    def test_unicode_error_message_keeps_name(self) -> None:
        self.assertScriptError("neighbors 안녕\n", 1, 1, "vertex '안녕' not found.")


class FormatHelperTests(unittest.TestCase):
    def test_format_names(self) -> None:
        self.assertEqual(format_names([]), "[]")
        self.assertEqual(format_names(["a"]), "[a]")
        self.assertEqual(format_names(["a", "b"]), "[a, b]")

    def test_format_neighbors(self) -> None:
        self.assertEqual(format_neighbors([]), "[]")
        self.assertEqual(format_neighbors([("a", 0), ("b", 12)]), "[a(0), b(12)]")

    def test_format_components(self) -> None:
        self.assertEqual(format_components([]), "[]")
        self.assertEqual(format_components([["a", "b"], ["c"]]), "[[a, b], [c]]")

    def test_format_distances(self) -> None:
        self.assertEqual(
            format_distances([("a", 0), ("b", None)]), "[a=0, b=inf]"
        )

    def test_format_path(self) -> None:
        self.assertEqual(format_path(["a", "b"], 5), "[a, b] = 5")

    def test_execute_with_default_variant(self) -> None:
        result = run_ops([Op(kind="empty", line=1, column=1)])
        self.assertEqual(result.variant, "undirected")
        self.assertEqual(result.output, "true\n")

    def test_execute_directed_variant(self) -> None:
        ops = [
            Op(kind="addEdge", line=1, column=1, args=["a", "b"], weight=1),
            Op(kind="hasEdge", line=2, column=1, args=["b", "a"]),
        ]
        result = execute(ops, "directed")
        self.assertEqual(result.variant, "directed")
        self.assertEqual(result.output, "false\n")


if __name__ == "__main__":
    unittest.main()
