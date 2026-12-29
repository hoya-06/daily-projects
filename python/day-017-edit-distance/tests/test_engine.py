"""Tests for executing parsed scripts against the edit-distance solver."""

from __future__ import annotations

import unittest

from editops.engine import RunResult, execute
from editops.errors import ScriptError
from editops.script import Source, parse_script


def run_text(text: str) -> RunResult:
    return execute(parse_script(Source("<test>", text.split("\n"))))


class ExecuteTests(unittest.TestCase):
    def test_kitten_script(self) -> None:
        result = run_text("setA kitten\nsetB sitting\ndistance\nalign\nops\n")
        self.assertEqual(
            result.output,
            "3\n"
            "source: k i t t e n -\n"
            "symbol: * | | | * | >\n"
            "target: s i t t i n g\n"
            "1: replace k->s\n"
            "2: keep i\n"
            "3: keep t\n"
            "4: keep t\n"
            "5: replace e->i\n"
            "6: keep n\n"
            "7: insert g\n",
        )
        self.assertEqual(result.operations, 5)
        self.assertEqual(result.runs, 3)
        self.assertEqual(result.dp_cells, 3 * 56)
        self.assertEqual(result.comparisons, 3 * 42)
        self.assertEqual(result.matches, 12)
        self.assertEqual(result.substitutions, 6)
        self.assertEqual(result.insertions, 3)
        self.assertEqual(result.deletions, 0)
        self.assertEqual(result.last_distance, 3)
        self.assertEqual((result.len_a, result.len_b), (6, 7))

    def test_default_stats_fields(self) -> None:
        result = run_text("")
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.runs, 0)
        self.assertEqual(result.dp_cells, 0)
        self.assertEqual(result.comparisons, 0)
        self.assertEqual(result.matches, 0)
        self.assertEqual(result.substitutions, 0)
        self.assertEqual(result.deletions, 0)
        self.assertEqual(result.insertions, 0)
        self.assertIsNone(result.last_distance)
        self.assertEqual((result.len_a, result.len_b), (0, 0))
        self.assertEqual(result.output, "")

    def test_set_without_argument_empties(self) -> None:
        result = run_text("setA abc\nsetA\nsetB def\nclearB\ndump\n")
        self.assertEqual(result.output, "A:\nB:\ncosts: 1 1 1\n")
        self.assertEqual((result.len_a, result.len_b), (0, 0))

    def test_clear_a_and_clear_b_only_touch_one_sequence(self) -> None:
        result = run_text("setA abc\nsetB def\nclearA\ndump\nclearB\ndump\n")
        self.assertEqual(
            result.output,
            "A:\nB: d e f\ncosts: 1 1 1\n"
            "A:\nB:\ncosts: 1 1 1\n",
        )

    def test_costs_are_validated_and_used(self) -> None:
        result = run_text(
            "setA kitten\nsetB sitting\ncosts 2 3 4\ndistance\ndump\n"
        )
        self.assertEqual(result.output, "10\nA: k i t t e n\nB: s i t t i n g\ncosts: 2 3 4\n")
        self.assertEqual(result.last_distance, 10)

    def test_clear_resets_state_but_keeps_counters(self) -> None:
        result = run_text("setA ab\nsetB b\ncosts 2 3 4\ndistance\nclear\ndump\ndistance\n")
        self.assertEqual(
            result.output,
            "3\n"
            "A:\nB:\ncosts: 1 1 1\n"
            "0\n",
        )
        self.assertEqual(result.operations, 7)
        self.assertEqual(result.runs, 2)
        self.assertEqual(result.dp_cells, 6 + 1)
        self.assertEqual(result.comparisons, 2)
        self.assertEqual(result.last_distance, 0)
        self.assertEqual((result.len_a, result.len_b), (0, 0))

    def test_table_command(self) -> None:
        result = run_text("setA ab\nsetB b\ntable\n")
        self.assertEqual(
            result.output,
            "0: 0 1\n1(a): 1 1\n2(b): 2 1\n",
        )
        self.assertEqual(result.runs, 1)
        self.assertEqual(result.last_distance, 1)

    def test_comment_and_blank_lines_do_not_count_as_operations(self) -> None:
        result = run_text("# comment\n\n  setA a\n\t# another\ndistance\n")
        self.assertEqual(result.output, "1\n")
        self.assertEqual(result.operations, 2)

    def test_runtime_error_carries_command_position(self) -> None:
        script = Source("s.edit", ["# hi", "setA " + "a" * 2000, "setB " + "b" * 2000, "  distance"])
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(script))
        error = caught.exception
        self.assertEqual((error.line, error.column), (4, 3))
        self.assertEqual(
            error.message,
            "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.",
        )

    def test_table_limit_error_carries_command_position(self) -> None:
        script = Source("s.edit", ["setA " + "a" * 199, "setB " + "b" * 10, "table"])
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(script))
        self.assertEqual(
            caught.exception.message,
            "table output is limited to 2000 cells (this table needs 2200).",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 1))

    def test_unicode_script(self) -> None:
        result = run_text("setA 안녕👋\nsetB 안녕-\ndistance\nops\ndump\n")
        self.assertEqual(
            result.output,
            "1\n"
            "1: keep 안\n"
            "2: keep 녕\n"
            "3: replace 👋->-\n"
            "A: 안 녕 👋\n"
            "B: 안 녕 -\n"
            "costs: 1 1 1\n",
        )
        self.assertEqual((result.len_a, result.len_b), (3, 3))

    def test_nul_code_point_script(self) -> None:
        result = run_text("setA a\x00b\nsetB a\x00c\ndistance\n")
        self.assertEqual(result.output, "1\n")
        self.assertEqual(result.len_a, 3)


if __name__ == "__main__":
    unittest.main()
