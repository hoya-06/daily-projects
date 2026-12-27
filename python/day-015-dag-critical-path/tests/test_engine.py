"""Tests for running a parsed script: outputs, counters and error positions."""

from __future__ import annotations

import unittest

from dagops.engine import RunResult, execute
from dagops.errors import ScriptError
from dagops.script import Source, parse_script


def run(text: str) -> RunResult:
    return execute(parse_script(Source("<test>", text.splitlines())))


class EngineOutputTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.vertices, 0)
        self.assertEqual(result.edges, 0)
        self.assertEqual(result.operations, 0)
        self.assertIsNone(result.last_duration)
        self.assertIsNone(result.last_order)
        self.assertIsNone(result.last_critical_path)

    def test_queries_and_output(self) -> None:
        result = run(
            "\n".join(
                [
                    "addVertex b",
                    "addVertex a",
                    "vertices",
                    "edges",
                    "empty",
                    "addEdge a b 4",
                    "vertices",
                    "edges",
                    "empty",
                    "toposort",
                    "schedule",
                    "criticalPath",
                    "dump",
                ]
            )
        )
        self.assertEqual(
            result.output,
            "2\n0\nfalse\n2\n1\nfalse\n"
            "[a, b]\n"
            "a: earliest=0, latest=0, slack=0\n"
            "b: earliest=4, latest=4, slack=0\n"
            "[a, b] = 4\n"
            "a: [b(4)]\n"
            "b: []\n",
        )
        self.assertEqual(result.vertices, 2)
        self.assertEqual(result.peak_vertices, 2)
        self.assertEqual(result.edges, 1)
        self.assertEqual(result.peak_edges, 1)
        self.assertEqual(result.operations, 13)
        self.assertEqual(result.adds, 3)
        self.assertEqual(result.topo_runs, 1)
        self.assertEqual(result.schedule_runs, 1)
        self.assertEqual(result.critical_runs, 1)
        self.assertEqual(result.last_duration, 4)
        self.assertEqual(result.last_order, ["a", "b"])
        self.assertEqual(result.last_critical_path, ["a", "b"])

    def test_schedule_prints_nothing_for_empty_graph(self) -> None:
        result = run("schedule")
        self.assertEqual(result.output, "")
        self.assertEqual(result.last_duration, 0)
        self.assertEqual(result.last_order, [])
        self.assertIsNone(result.last_critical_path)

    def test_toposort_empty_graph(self) -> None:
        result = run("toposort")
        self.assertEqual(result.output, "[]\n")
        self.assertEqual(result.last_order, [])
        self.assertIsNone(result.last_duration)

    def test_critical_path_empty_graph(self) -> None:
        result = run("criticalPath")
        self.assertEqual(result.output, "[] = 0\n")
        self.assertEqual(result.last_critical_path, [])
        self.assertEqual(result.last_order, [])
        self.assertEqual(result.last_duration, 0)

    def test_peak_tracking_across_clear(self) -> None:
        result = run(
            "\n".join(
                [
                    "addVertex a",
                    "addVertex b",
                    "addEdge a b 1",
                    "clear",
                    "addVertex c",
                    "vertices",
                    "edges",
                ]
            )
        )
        self.assertEqual(result.output, "1\n0\n")
        self.assertEqual(result.vertices, 1)
        self.assertEqual(result.peak_vertices, 2)
        self.assertEqual(result.edges, 0)
        self.assertEqual(result.peak_edges, 1)
        self.assertIsNone(result.last_duration)
        self.assertIsNone(result.last_order)
        self.assertIsNone(result.last_critical_path)

    def test_last_results_survive_later_queries(self) -> None:
        result = run(
            "\n".join(
                [
                    "addVertex a",
                    "addVertex b",
                    "addEdge a b 2",
                    "criticalPath",
                    "vertices",
                    "toposort",
                ]
            )
        )
        self.assertEqual(result.output, "[a, b] = 2\n2\n[a, b]\n")
        self.assertEqual(result.last_duration, 2)
        self.assertEqual(result.last_critical_path, ["a", "b"])
        self.assertEqual(result.last_order, ["a", "b"])

    def test_schedule_and_critical_path_update_last_order(self) -> None:
        result = run(
            "\n".join(
                ["addVertex b", "addVertex a", "addEdge b a 1", "schedule", "criticalPath"]
            )
        )
        self.assertEqual(
            result.output,
            "b: earliest=0, latest=0, slack=0\n"
            "a: earliest=1, latest=1, slack=0\n"
            "[b, a] = 1\n",
        )
        self.assertEqual(result.last_order, ["b", "a"])


class EngineErrorTests(unittest.TestCase):
    def test_duplicate_vertex_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("  addVertex a\naddVertex a")
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 1, "vertex 'a' already exists."),
        )

    def test_missing_vertex_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("addVertex a\n  addEdge a b 3")
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 3, "vertex 'b' does not exist."),
        )

    def test_self_loop_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("addVertex a\naddEdge a a 1")
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 1, "self-loop on 'a' is not allowed."),
        )

    def test_cycle_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\n  toposort")
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (5, 3, "cycle detected: [a, b]."),
        )

    def test_overflow_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(
                "addVertex a\naddVertex b\naddVertex c\n"
                "addEdge a b 9223372036854775807\naddEdge b c 1\nschedule"
            )
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (6, 1, "earliest time overflow on edge 'b' -> 'c'."),
        )

    def test_syntax_error_beats_earlier_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("addVertex a\naddVertex a\nbogus")
        self.assertEqual(caught.exception.line, 3)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")

    def test_failure_stops_remaining_operations(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("toposort\naddVertex a\naddVertex a\ntoposort")
        self.assertEqual(caught.exception.line, 3)
