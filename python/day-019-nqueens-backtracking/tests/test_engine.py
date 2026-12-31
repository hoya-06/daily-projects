"""Tests for running parsed scripts and collecting results."""

from __future__ import annotations

import unittest

from nqueensops.engine import execute
from nqueensops.errors import ScriptError
from nqueensops.script import Source, parse_script, split_lines


def run(text: str):
    return execute(parse_script(Source("<test>", split_lines(text))))


class EngineTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.board_size, 8)
        self.assertEqual(result.fixed_queens, 0)
        self.assertIsNone(result.last_solution)
        self.assertEqual(
            (
                result.solves, result.counts, result.lists, result.nodes_visited,
                result.placements, result.backtracks, result.constraint_checks,
                result.solutions_found,
            ),
            (0, 0, 0, 0, 0, 0, 0, 0),
        )

    def test_comment_and_blank_only(self) -> None:
        result = run("# hi\n\n   \n\t# there\n")
        self.assertEqual(result.operations, 0)

    def test_full_session(self) -> None:
        result = run(
            "size 4\n"
            "solve\n"
            "count\n"
            "list 2\n"
            "place 0 1\n"
            "solve\n"
            "dump\n"
            "remove 0 1\n"
            "clear\n"
            "solve\n"
        )
        self.assertEqual(
            result.output,
            "[1, 3, 0, 2]\n"
            ". Q . .\n"
            ". . . Q\n"
            "Q . . .\n"
            ". . Q .\n"
            "2\n"
            "[1, 3, 0, 2]\n"
            "[2, 0, 3, 1]\n"
            "[1, 3, 0, 2]\n"
            ". Q . .\n"
            ". . . Q\n"
            "Q . . .\n"
            ". . Q .\n"
            "size: 4\n"
            "fixed: [(0, 1)]\n"
            "board:\n"
            ". Q . .\n"
            ". . . .\n"
            ". . . .\n"
            ". . . .\n"
            "[0, 4, 7, 5, 2, 6, 1, 3]\n"
            "Q . . . . . . .\n"
            ". . . . Q . . .\n"
            ". . . . . . . Q\n"
            ". . . . . Q . .\n"
            ". . Q . . . . .\n"
            ". . . . . . Q .\n"
            ". Q . . . . . .\n"
            ". . . Q . . . .\n",
        )
        self.assertEqual(result.operations, 10)
        self.assertEqual(result.solves, 3)
        self.assertEqual(result.counts, 1)
        self.assertEqual(result.lists, 1)
        self.assertEqual(result.board_size, 8)
        self.assertEqual(result.fixed_queens, 0)
        self.assertEqual(result.last_solution, [0, 4, 7, 5, 2, 6, 1, 3])
        self.assertEqual(result.solutions_found, 1 + 2 + 2 + 1 + 1)

    def test_size_resets_fixed_queens_and_last_solution(self) -> None:
        result = run("size 4\nsolve\nplace 0 1\nsize 6\n")
        self.assertEqual(result.board_size, 6)
        self.assertEqual(result.fixed_queens, 0)
        self.assertIsNone(result.last_solution)
        self.assertEqual(result.solves, 1)

    def test_runtime_error_reports_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("size 4\nplace 0 1\n  place 0 2\n")
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (3, 3))
        self.assertEqual(
            exc.message,
            "queen at (0, 2) conflicts with fixed queen at (0, 1).",
        )

    def test_runtime_error_outside_board(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("size 4\nremove 3 4\n")
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (2, 1))
        self.assertEqual(exc.message, "position (3, 4) is outside the 4 x 4 board.")

    def test_runtime_error_no_fixed_queen(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("size 4\nplace 1 2\nremove 1 3\n")
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (3, 1))
        self.assertEqual(exc.message, "no fixed queen at (1, 3).")

    def test_runtime_error_count_limit(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("size 14\n  count\n")
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (2, 3))
        self.assertEqual(exc.message, "board size 14 exceeds the count limit of 13.")

    def test_count_limit_does_not_block_solve_or_list(self) -> None:
        result = run("size 14\nsolve\nlist 2\n")
        lines = result.output.splitlines()
        self.assertEqual(len(lines), 1 + 14 + 2)
        self.assertEqual(result.solves, 1)
        self.assertEqual(result.lists, 1)

    def test_default_list_limit_is_ten(self) -> None:
        result = run("size 8\nlist\n")
        self.assertEqual(len(result.output.splitlines()), 10)
        self.assertEqual(result.solutions_found, 10)
        self.assertEqual(result.output.splitlines()[0], "[0, 4, 7, 5, 2, 6, 1, 3]")

    def test_syntax_error_wins_over_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("place 9 0\nbogus\n")
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (2, 1))
        self.assertEqual(exc.message, "unknown command 'bogus'.")

    def test_failed_run_produces_no_result(self) -> None:
        # The engine raises instead of returning partial output.
        with self.assertRaises(ScriptError):
            run("size 4\nsolve\nplace 9 0\n")

    def test_clear_after_fixed_and_solved(self) -> None:
        result = run("size 4\nplace 0 1\nsolve\nclear\ndump\n")
        self.assertEqual(result.operations, 5)
        self.assertEqual(result.solves, 1)
        self.assertEqual(result.board_size, 8)
        self.assertEqual(result.fixed_queens, 0)
        self.assertIsNone(result.last_solution)
        self.assertIn("size: 8\nfixed: []\nboard:\n", result.output)

    def test_dump_is_read_only(self) -> None:
        result = run("size 4\nplace 0 1\ndump\n")
        self.assertEqual(result.operations, 3)
        self.assertEqual(result.solves + result.counts + result.lists, 0)
        self.assertEqual(result.nodes_visited, 0)
        self.assertEqual(result.fixed_queens, 1)


if __name__ == "__main__":
    unittest.main()
