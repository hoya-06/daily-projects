"""Tests for executing parsed operations and collecting the run result."""

from __future__ import annotations

import unittest

from dsuops.engine import execute, format_components, format_names
from dsuops.errors import ScriptError
from dsuops.script import Source, parse_script


def run_text(text: str):
    return execute(parse_script(Source("s", text.split("\n"))))


class FormatTests(unittest.TestCase):
    def test_format_names(self) -> None:
        self.assertEqual(format_names([]), "[]")
        self.assertEqual(format_names(["a"]), "[a]")
        self.assertEqual(format_names(["a", "b"]), "[a, b]")

    def test_format_components(self) -> None:
        self.assertEqual(format_components([]), "[]")
        self.assertEqual(format_components([["a", "b"], ["c"]]), "[[a, b], [c]]")
        self.assertEqual(format_components([["가", "👋"]]), "[[가, 👋]]")


class ExecuteTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run_text("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.vertices, 0)
        self.assertEqual(result.operations, 0)
        self.assertIsNone(result.last_mst_weight)

    def test_add_and_counters(self) -> None:
        result = run_text("add a\nadd b\nadd c\n")
        self.assertEqual(result.output, "")
        self.assertEqual(result.vertices, 3)
        self.assertEqual(result.peak_vertices, 3)
        self.assertEqual(result.component_count, 3)
        self.assertEqual(result.operations, 3)
        self.assertEqual(result.adds, 3)

    def test_output_lines_in_order(self) -> None:
        result = run_text(
            "add a\nadd b\nadd c\nfind a\nunion a b\nsame a b\nsame a c\nsize b\ncomponents\n"
        )
        self.assertEqual(
            result.output.splitlines(),
            ["a", "true", "false", "2", "[[a, b], [c]]"],
        )
        self.assertEqual(result.unions, 1)
        self.assertEqual(result.noops, 0)
        self.assertEqual(result.component_count, 2)

    def test_peak_vertices_tracks_growth_and_clear(self) -> None:
        result = run_text("add a\nadd b\nclear\nadd c\nadd d\nadd e\nclear\n")
        self.assertEqual(result.vertices, 0)
        self.assertEqual(result.peak_vertices, 3)
        self.assertEqual(result.operations, 7)
        self.assertEqual(result.adds, 5)
        self.assertEqual(result.component_count, 0)

    def test_mst_line_and_counters(self) -> None:
        result = run_text(
            "add a\nadd b\nadd c\nedge a b 1\nedge b c 2\nedge a c 3\nmst\n"
        )
        self.assertEqual(result.output, "[a-b(1), b-c(2)] = 3\n")
        self.assertEqual(result.edges, 3)
        self.assertEqual(result.mst_runs, 1)
        self.assertEqual(result.sorts, 1)
        self.assertEqual(result.edges_examined, 3)
        self.assertEqual(result.edges_accepted, 2)
        self.assertEqual(result.last_mst_weight, 3)

    def test_mst_disconnected_line(self) -> None:
        result = run_text("add a\nadd b\nadd c\nedge a b 4\nmst\n")
        self.assertEqual(result.output, "[a-b(4)] = 4 (disconnected: 2 components)\n")

    def test_dump_lines_follow_index_order(self) -> None:
        result = run_text("add z\nadd a\nunion z a\ndump\n")
        self.assertEqual(
            result.output.splitlines(),
            ["z: parent=z, size=2, root=z", "a: parent=z, size=2, root=z"],
        )

    def test_clear_keeps_cumulative_counters(self) -> None:
        result = run_text("add a\nadd b\nunion a b\nedge a b 2\nmst\nclear\nmst\n")
        self.assertEqual(result.mst_runs, 2)
        self.assertEqual(result.unions, 1)
        self.assertEqual(result.edges, 0)
        self.assertEqual(result.output, "[a-b(2)] = 2\n[] = 0\n")
        self.assertEqual(result.last_mst_weight, 0)

    def test_runtime_error_positions(self) -> None:
        cases = [
            ("add a\nadd a\n", 2, 1, "vertex 'a' already exists."),
            ("  find z\n", 1, 3, "vertex 'z' does not exist."),
            ("add a\nadd b\n  union a q\n", 3, 3, "vertex 'q' does not exist."),
            ("add a\n   edge a a 1\n", 2, 4, "self-loop on 'a' is not allowed."),
        ]
        for text, line, column, message in cases:
            with self.assertRaises(ScriptError) as caught:
                run_text(text)
            self.assertEqual((caught.exception.line, caught.exception.column), (line, column))
            self.assertEqual(caught.exception.message, message)

    def test_overflow_error_at_mst_command(self) -> None:
        text = "add a\nadd b\nedge a b 9223372036854775807\nadd c\nedge b c 1\n  mst\n"
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(Source("s", text.split("\n"))))
        self.assertEqual((caught.exception.line, caught.exception.column), (6, 3))
        self.assertEqual(caught.exception.message, "total weight overflow on edge 'a-b'.")

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        source = Source("s", ["find nobody", "add a b"])
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(source))
        self.assertEqual(caught.exception.message, "unexpected argument 'b'.")

    def test_unicode_names_round_trip(self) -> None:
        result = run_text(
            "add 가\nadd \ue000\nadd 👋\nunion 👋 가\ncomponents\nsize 가\nfind 👋\n"
        )
        self.assertEqual(
            result.output.splitlines(),
            ["[[가, 👋], [\ue000]]", "2", "가"],
        )

    def test_blank_and_comment_lines_do_not_count_as_operations(self) -> None:
        result = run_text("# comment\n\n   \nadd a\n# done\n")
        self.assertEqual(result.operations, 1)
        self.assertEqual(result.adds, 1)


if __name__ == "__main__":
    unittest.main()
