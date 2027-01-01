"""Tests for the engine: running parsed scripts, outputs, runtime errors."""

from __future__ import annotations

import unittest

from sudokuops.engine import execute, format_candidates
from sudokuops.errors import ScriptError
from sudokuops.script import Op, Source, parse_script

EASY = "530070000600195000098000060800060003400803001700020006060000280000419005000080079"
SOLVED = "534678912672195348198342567859761423426853791713924856961537284287419635345286179"
UNSAT = "054678912672195348198342567809761423426853791713924856961537284287419635345286179"
MULTI2 = "534008912672195348198342567859001423426853791713924856961537284287419635345286179"

GRID_SOLVED = """+-------+-------+-------+
| 5 3 4 | 6 7 8 | 9 1 2 |
| 6 7 2 | 1 9 5 | 3 4 8 |
| 1 9 8 | 3 4 2 | 5 6 7 |
+-------+-------+-------+
| 8 5 9 | 7 6 1 | 4 2 3 |
| 4 2 6 | 8 5 3 | 7 9 1 |
| 7 1 3 | 9 2 4 | 8 5 6 |
+-------+-------+-------+
| 9 6 1 | 5 3 7 | 2 8 4 |
| 2 8 7 | 4 1 9 | 6 3 5 |
| 3 4 5 | 2 8 6 | 1 7 9 |
+-------+-------+-------+
"""


def run_text(text: str):
    return execute(parse_script(Source("t.sd", text.splitlines())))


class ExecuteTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run_text("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.given_count, 0)
        self.assertEqual(result.empty_cells, 81)
        self.assertIsNone(result.last_solution)

    def test_format_candidates(self) -> None:
        self.assertEqual(format_candidates([]), "[]")
        self.assertEqual(format_candidates([5]), "[5]")
        self.assertEqual(format_candidates([1, 3, 7]), "[1, 3, 7]")

    def test_set_unset_candidates(self) -> None:
        result = run_text("set 0 0 5\nunset 0 0\ncandidates 0 0\n")
        self.assertEqual(result.output, "[1, 2, 3, 4, 5, 6, 7, 8, 9]\n")
        self.assertEqual(result.operations, 3)
        self.assertEqual(result.given_count, 0)
        self.assertEqual(result.empty_cells, 81)

    def test_candidates_outputs(self) -> None:
        result = run_text(
            f"puzzle {EASY}\ncandidates 0 0\ncandidates 0 2\ncandidates 0 3\n"
        )
        self.assertEqual(result.output, "[5]\n[1, 2, 4]\n[2, 6]\n")
        self.assertEqual(result.operations, 4)
        self.assertEqual(result.given_count, 30)
        self.assertEqual(result.empty_cells, 51)

    def test_solve_easy_output(self) -> None:
        result = run_text(f"puzzle {EASY}\nsolve\n")
        self.assertEqual(result.output, GRID_SOLVED)
        self.assertEqual(result.operations, 2)
        self.assertEqual(result.solves, 1)
        self.assertEqual(result.last_solution, SOLVED)
        self.assertEqual(result.solutions_found, 1)
        self.assertEqual(result.given_count, 30)
        self.assertEqual(result.empty_cells, 51)

    def test_solve_no_solution(self) -> None:
        result = run_text(f"puzzle {UNSAT}\nsolve\n")
        self.assertEqual(result.output, "no solution.\n")
        self.assertIsNone(result.last_solution)
        self.assertEqual(result.solves, 1)
        self.assertEqual(result.nodes_visited, 9)

    def test_count_outputs(self) -> None:
        result = run_text(f"puzzle {MULTI2}\ncount\ncount 1\ncount 3\n")
        self.assertEqual(result.output, "2 (exact)\n1 (capped)\n2 (exact)\n")
        self.assertEqual(result.counts, 3)
        self.assertEqual(result.solves, 0)
        self.assertEqual(result.operations, 4)
        self.assertEqual(result.solutions_found, 5)

    def test_count_default_limit(self) -> None:
        result = run_text("count\n")
        self.assertEqual(result.output, "1000 (capped)\n")
        self.assertEqual(result.solutions_found, 1000)
        self.assertEqual(result.counts, 1)

    def test_dump_output(self) -> None:
        result = run_text("set 0 0 5\nset 4 7 9\ndump\n")
        lines = result.output.splitlines()
        self.assertEqual(lines[0], "givens: 2")
        self.assertEqual(lines[1], "empty: 79")
        self.assertEqual(lines[2], "board:")
        self.assertEqual(lines[3], "+-------+-------+-------+")
        self.assertEqual(lines[4], "| 5 . . | . . . | . . . |")
        self.assertEqual(lines[9], "| . . . | . . . | . 9 . |")
        self.assertEqual(lines[15], "+-------+-------+-------+")
        self.assertEqual(result.operations, 3)
        self.assertIsNone(result.last_solution)

    def test_clear_and_last_solution(self) -> None:
        result = run_text(f"puzzle {EASY}\nsolve\nclear\n")
        self.assertEqual(result.operations, 3)
        self.assertEqual(result.solves, 1)
        self.assertIsNone(result.last_solution)
        self.assertEqual(result.given_count, 0)
        self.assertEqual(result.empty_cells, 81)
        self.assertEqual(result.nodes_visited, 37652)

    def test_board_change_resets_last_solution(self) -> None:
        for change in ("set 0 2 4", "unset 0 0", f"puzzle {EASY}", "clear"):
            with self.subTest(change=change):
                result = run_text(f"puzzle {EASY}\nsolve\n{change}\n")
                self.assertIsNone(result.last_solution)
                self.assertEqual(result.solves, 1)

    def test_operations_count_includes_every_successful_command(self) -> None:
        result = run_text("clear\ndump\ncount 2\nsolve\ncandidates 0 0\n")
        self.assertEqual(result.operations, 5)
        self.assertEqual(result.counts, 1)
        self.assertEqual(result.solves, 1)

    def test_runtime_error_duplicate_given(self) -> None:
        ops = parse_script(Source("t.sd", ["set 1 2 5", "set 1 2 6", "solve"]))
        with self.assertRaises(ScriptError) as caught:
            execute(ops)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.column, 1)
        self.assertEqual(caught.exception.message, "a given is already set at (1, 2).")

    def test_runtime_error_conflict(self) -> None:
        ops = parse_script(Source("t.sd", ["set 0 0 5", "  set 0 8 5"]))
        with self.assertRaises(ScriptError) as caught:
            execute(ops)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.column, 3)
        self.assertEqual(
            caught.exception.message, "given at (0, 8) conflicts with given at (0, 0)."
        )

    def test_runtime_error_unset_missing(self) -> None:
        ops = parse_script(Source("t.sd", ["set 0 0 5", "unset 0 1"]))
        with self.assertRaises(ScriptError) as caught:
            execute(ops)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.column, 1)
        self.assertEqual(caught.exception.message, "no given at (0, 1).")

    def test_runtime_error_puzzle_conflict(self) -> None:
        bad = list(EASY)
        bad[8] = "5"
        ops = parse_script(Source("t.sd", [f"puzzle {''.join(bad)}"]))
        with self.assertRaises(ScriptError) as caught:
            execute(ops)
        self.assertEqual(caught.exception.line, 1)
        self.assertEqual(caught.exception.column, 1)
        self.assertEqual(
            caught.exception.message, "given at (0, 8) conflicts with given at (0, 0)."
        )

    def test_failed_run_has_no_output(self) -> None:
        # solve produces output, then a runtime error discards it all.
        ops = parse_script(Source("t.sd", [f"puzzle {EASY}", "solve", "unset 0 2"]))
        with self.assertRaises(ScriptError):
            execute(ops)

    def test_unknown_op_kind_is_reported(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            execute([Op("bogus", 3, 2)])
        self.assertEqual(caught.exception.line, 3)
        self.assertEqual(caught.exception.column, 2)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")


if __name__ == "__main__":
    unittest.main()
