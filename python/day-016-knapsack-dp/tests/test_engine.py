"""Tests for running a parsed script: outputs, counters and error positions."""

from __future__ import annotations

import unittest

from knapops.engine import RunResult, execute
from knapops.errors import ScriptError
from knapops.script import Source, parse_script


def run(text: str) -> RunResult:
    return execute(parse_script(Source("<test>", text.splitlines())))


class EngineOutputTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.items, 0)
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.adds, 0)
        self.assertEqual(result.removes, 0)
        self.assertEqual(result.solves, 0)
        self.assertEqual(result.dp_cells, 0)
        self.assertEqual(result.transitions, 0)
        self.assertEqual(result.comparisons, 0)
        self.assertIsNone(result.last_capacity)
        self.assertIsNone(result.last_value)
        self.assertIsNone(result.last_weight)
        self.assertIsNone(result.last_chosen)

    def test_queries_and_output(self) -> None:
        result = run(
            "\n".join(
                [
                    "add banana 3 4",
                    "add apple 2 3",
                    "items",
                    "size",
                    "empty",
                    "dump",
                    "solve 4",
                    "table 2",
                    "remove apple",
                    "items",
                    "size",
                    "clear",
                    "empty",
                    "size",
                    "items",
                ]
            )
        )
        self.assertEqual(
            result.output,
            "[apple(w=2, v=3), banana(w=3, v=4)]\n"
            "2\n"
            "false\n"
            "1: apple (w=2, v=3)\n"
            "2: banana (w=3, v=4)\n"
            "[banana] = 4 (weight=3/4)\n"
            "0: 0 0 0\n"
            "1(apple): 0 0 3\n"
            "2(banana): 0 0 3\n"
            "[banana(w=3, v=4)]\n"
            "1\n"
            "true\n"
            "0\n"
            "[]\n",
        )

    def test_solve_chooses_best_fitting(self) -> None:
        result = run("add apple 2 3\nadd banana 3 4\nsolve 4\n")
        self.assertEqual(result.output, "[banana] = 4 (weight=3/4)\n")
        self.assertEqual(result.last_capacity, 4)
        self.assertEqual(result.last_value, 4)
        self.assertEqual(result.last_weight, 3)
        self.assertEqual(result.last_chosen, ["banana"])

    def test_empty_solve_output(self) -> None:
        result = run("solve 0\nsolve 5\n")
        self.assertEqual(result.output, "[] = 0 (weight=0/0)\n[] = 0 (weight=0/5)\n")
        self.assertEqual(result.last_chosen, [])
        self.assertEqual(result.last_capacity, 5)
        self.assertEqual(result.solves, 2)

    def test_counters_and_peak(self) -> None:
        result = run(
            "\n".join(
                [
                    "add a 2 3",
                    "add b 2 4",
                    "add c 1 1",
                    "solve 3",
                    "remove b",
                    "solve 2",
                    "clear",
                    "add d 1 1",
                ]
            )
        )
        self.assertEqual(result.items, 1)
        self.assertEqual(result.peak_items, 3)
        self.assertEqual(result.operations, 8)
        self.assertEqual(result.adds, 4)
        self.assertEqual(result.removes, 1)
        self.assertEqual(result.solves, 2)
        # solve 3 with 3 items: 4 rows x 4 cols = 16 cells, transitions 12
        # solve 2 with 2 items: 3 rows x 3 cols = 9 cells, transitions 6
        self.assertEqual(result.dp_cells, 16 + 9)
        self.assertEqual(result.transitions, 12 + 6)
        # solve 3: a(w2): 2, b(w2): 2, c(w1): 3 → 7 ; solve 2: a(w2): 1, c(w1): 2 → 3
        self.assertEqual(result.comparisons, 7 + 3)
        self.assertIsNone(result.last_capacity)
        self.assertIsNone(result.last_value)
        self.assertIsNone(result.last_weight)
        self.assertIsNone(result.last_chosen)
        self.assertEqual(result.output, "[b, c] = 5 (weight=3/3)\n[a] = 3 (weight=2/2)\n")

    def test_last_results_survive_later_queries(self) -> None:
        result = run(
            "add a 2 3\nsolve 2\nitems\nsize\nempty\ndump\n"
        )
        self.assertEqual(
            result.output,
            "[a] = 3 (weight=2/2)\n"
            "[a(w=2, v=3)]\n"
            "1\n"
            "false\n"
            "1: a (w=2, v=3)\n",
        )
        self.assertEqual(result.last_chosen, ["a"])
        self.assertEqual(result.last_value, 3)
        self.assertEqual(result.last_weight, 2)
        self.assertEqual(result.last_capacity, 2)

    def test_table_updates_last_results(self) -> None:
        result = run("add a 1 2\nadd b 2 3\ntable 2\n")
        self.assertEqual(
            result.output,
            "0: 0 0 0\n"
            "1(a): 0 2 2\n"
            "2(b): 0 2 3\n",
        )
        self.assertEqual(result.last_capacity, 2)
        self.assertEqual(result.last_value, 3)
        self.assertEqual(result.last_weight, 2)
        self.assertEqual(result.last_chosen, ["b"])
        self.assertEqual(result.solves, 1)

    def test_failed_solve_after_changes(self) -> None:
        # Removing an item changes the DP rows and the chosen subset.
        result = run(
            "\n".join(
                [
                    "add a 2 3",
                    "add b 3 4",
                    "solve 3",
                    "remove b",
                    "solve 3",
                ]
            )
        )
        self.assertEqual(
            result.output,
            "[b] = 4 (weight=3/3)\n[a] = 3 (weight=2/3)\n",
        )

    def test_zero_weight_item_taken_always(self) -> None:
        result = run("add feather 0 7\nadd rock 2 5\nsolve 0\n")
        self.assertEqual(result.output, "[feather] = 7 (weight=0/0)\n")


class EngineErrorTests(unittest.TestCase):
    def test_duplicate_item_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("  add a 1 2\nadd a 2 3")
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 1, "item 'a' already exists."),
        )

    def test_missing_remove_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("add a 1 2\n  remove b")
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 3, "item 'b' does not exist."),
        )

    def test_overflow_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(
                "add a 1 9223372036854775807\n"
                "add b 1 1\n"
                "  solve 2"
            )
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (3, 3, "value overflow on item 'b' at capacity 2."),
        )

    def test_overflow_in_table_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(
                "add a 1 9223372036854775807\n"
                "add b 1 1\n"
                "table 2"
            )
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (3, 1, "value overflow on item 'b' at capacity 2."),
        )

    def test_cell_cap_error_position(self) -> None:
        lines = [f"add i{index} 1 1" for index in range(101)] + ["  solve 1000000"]
        with self.assertRaises(ScriptError) as caught:
            run("\n".join(lines))
        self.assertEqual(
            (caught.exception.line, caught.exception.column),
            (102, 3),
        )
        self.assertEqual(
            caught.exception.message,
            "DP table needs 102 x 1000001 = 102000102 cells, exceeding the 4000000-cell limit.",
        )

    def test_table_output_limit_error_position(self) -> None:
        lines = [f"add i{index} 1 1" for index in range(10)] + ["  table 200"]  # 11 x 201 = 2211 cells
        with self.assertRaises(ScriptError) as caught:
            run("\n".join(lines))
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (11, 3, "table output is limited to 2000 cells (this table needs 2211)."),
        )

    def test_syntax_error_beats_earlier_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("add a 1 2\nadd a 1 2\nbogus")
        self.assertEqual(caught.exception.line, 3)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")

    def test_failure_stops_remaining_operations(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("solve 3\nadd a 1 2\nadd a 1 2\nsolve 3")
        self.assertEqual(caught.exception.line, 3)


if __name__ == "__main__":
    unittest.main()
