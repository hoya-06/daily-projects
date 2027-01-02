"""Tests for executing a parsed script and collecting outputs and counters."""

from __future__ import annotations

import unittest

from intervalops.engine import execute
from intervalops.errors import ScriptError
from intervalops.script import Source, parse_script


def run_text(text: str):
    return execute(parse_script(Source("s.iv", text.splitlines())))


class ExecuteTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run_text("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.interval_count, 0)
        self.assertEqual(result.peak_intervals, 0)
        self.assertIsNone(result.last_schedule_count)
        self.assertIsNone(result.last_weighted_value)

    def test_comments_and_blank_lines_do_not_count(self) -> None:
        result = run_text("# hello\n\n   \nclear\n")
        self.assertEqual(result.operations, 1)

    def test_sample_script(self) -> None:
        text = (
            "add a 1 4\n"
            "add b 3 5\n"
            "add c 0 6\n"
            "add d 5 7\n"
            "schedule\n"
            "weighted 1\n"
        )
        with self.assertRaises(ScriptError) as caught:
            parse_script(Source("x", text.splitlines()))
        self.assertEqual(caught.exception.line, 6)
        self.assertEqual(caught.exception.message, "unexpected argument '1'.")

        script = "add a 1 4\nadd b 3 5\nadd c 0 6\nadd d 5 7 3\nschedule\nweighted\nmerge\ndump\n"
        result = run_text(script)
        self.assertEqual(
            result.output,
            "[a, d] (count=2)\n"
            "[a, d] = 4 (count=2)\n"
            "[0, 7)\n"
            "a: [1, 4) w=1\n"
            "b: [3, 5) w=1\n"
            "c: [0, 6) w=1\n"
            "d: [5, 7) w=3\n",
        )
        self.assertEqual(result.operations, 8)
        self.assertEqual(result.adds, 4)
        self.assertEqual(result.schedules, 1)
        self.assertEqual(result.weighteds, 1)
        self.assertEqual(result.merges, 1)
        self.assertEqual(result.sorts, 3)
        self.assertEqual(result.last_schedule_count, 2)
        self.assertEqual(result.last_weighted_value, 4)

    def test_runtime_error_position(self) -> None:
        script = Source("s.iv", ["add a 1 3", "add b 3 5", "  remove a", "  remove a"])
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(script))
        self.assertEqual(caught.exception.line, 4)
        self.assertEqual(caught.exception.column, 3)
        self.assertEqual(caught.exception.message, "interval 'a' does not exist.")

    def test_duplicate_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run_text("add a 1 3\nadd a 3 5\n")
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.column, 1)
        self.assertEqual(caught.exception.message, "interval 'a' already exists.")

    def test_weight_overflow_position(self) -> None:
        script = "add a 0 1 9223372036854775807\n\nadd b 1 2 1\nweighted\n"
        with self.assertRaises(ScriptError) as caught:
            run_text(script)
        self.assertEqual(caught.exception.line, 4)
        self.assertEqual(caught.exception.column, 1)
        self.assertEqual(caught.exception.message, "weight overflow on interval 'b'.")

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        # Duplicate add on line 2 would fail at runtime, but line 4 is a syntax error.
        source = Source("s.iv", ["add a 1 3", "add a 4 5", "schedule", "add broken"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 4)
        self.assertEqual(caught.exception.message, "add requires 3 arguments.")

    def test_peak_intervals(self) -> None:
        result = run_text("add a 1 2\nadd b 2 3\nadd c 3 4\nremove a\nadd d 4 5\nclear\nadd e 5 6\n")
        self.assertEqual(result.peak_intervals, 3)
        self.assertEqual(result.interval_count, 1)
        self.assertEqual(result.adds, 5)
        self.assertEqual(result.removes, 1)
        self.assertEqual(result.operations, 7)

    def test_clear_resets_last_but_keeps_counters(self) -> None:
        result = run_text("add a 1 3\nschedule\nweighted\nclear\n")
        self.assertEqual(result.schedules, 1)
        self.assertEqual(result.weighteds, 1)
        self.assertEqual(result.sorts, 2)
        self.assertEqual(result.interval_count, 0)
        self.assertEqual(result.peak_intervals, 1)
        self.assertIsNone(result.last_schedule_count)
        self.assertIsNone(result.last_weighted_value)

    def test_operations_count_every_command(self) -> None:
        result = run_text("clear\ndump\nschedule\nweighted\nmerge\n")
        self.assertEqual(result.operations, 5)
        self.assertEqual(
            result.output,
            "[] (count=0)\n[] = 0 (count=0)\n",
        )
        self.assertEqual(result.last_schedule_count, 0)
        self.assertEqual(result.last_weighted_value, 0)

    def test_add_after_weighted_resets_last_value_but_not_counters(self) -> None:
        result = run_text("add a 1 3 5\nweighted\nadd b 3 5 2\n")
        self.assertEqual(result.weighteds, 1)
        self.assertIsNone(result.last_weighted_value)
        self.assertIsNone(result.last_schedule_count)


if __name__ == "__main__":
    unittest.main()
