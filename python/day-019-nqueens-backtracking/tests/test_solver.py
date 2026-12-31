"""Tests for the N-Queens solver: solutions, fixed queens and counters."""

from __future__ import annotations

import unittest

from nqueensops.errors import SolverError
from nqueensops.solver import (
    COUNT_LIMIT,
    DEFAULT_LIST_LIMIT,
    DEFAULT_SIZE,
    MAX_SIZE,
    NQueens,
    format_board,
    format_solution,
)

OEIS_A000170 = {
    1: 1,
    2: 0,
    3: 0,
    4: 2,
    5: 10,
    6: 4,
    7: 40,
    8: 92,
    9: 352,
    10: 724,
    11: 2680,
    12: 14200,
}


def is_valid_solution(solution, size, fixed=None):
    """Checks that *solution* is a legal N-Queens placement (and respects fixed)."""
    if len(solution) != size:
        return False
    if any(column < 0 or column >= size for column in solution):
        return False
    if len(set(solution)) != size:
        return False
    for first in range(size):
        for second in range(first + 1, size):
            if abs(solution[first] - solution[second]) == second - first:
                return False
    if fixed:
        for row, column in fixed.items():
            if solution[row] != column:
                return False
    return True


class BasicSolverTests(unittest.TestCase):
    def test_defaults(self) -> None:
        solver = NQueens()
        self.assertEqual(solver.size, DEFAULT_SIZE)
        self.assertEqual(solver.fixed_count, 0)
        self.assertIsNone(solver.last_solution)
        self.assertEqual(DEFAULT_LIST_LIMIT, 10)
        self.assertEqual(MAX_SIZE, 16)

    def test_solve_4(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        lines = solver.solve()
        self.assertEqual(
            lines,
            [
                "[1, 3, 0, 2]",
                ". Q . .",
                ". . . Q",
                "Q . . .",
                ". . Q .",
            ],
        )
        self.assertEqual(solver.last_solution, [1, 3, 0, 2])
        self.assertEqual(solver.solves, 1)
        self.assertEqual(solver.solutions_found, 1)
        self.assertEqual(solver.backtracks, 4)
        self.assertEqual(solver.nodes_visited, 26)
        self.assertEqual(solver.placements, 8)
        self.assertEqual(solver.constraint_checks, 53)

    def test_solve_1(self) -> None:
        solver = NQueens()
        solver.set_size(1)
        self.assertEqual(solver.solve(), ["[0]", "Q"])
        self.assertEqual(solver.nodes_visited, 1)
        self.assertEqual(solver.placements, 1)
        self.assertEqual(solver.backtracks, 0)
        self.assertEqual(solver.constraint_checks, 3)

    def test_unsolvable_sizes(self) -> None:
        for size in (2, 3):
            with self.subTest(size=size):
                solver = NQueens()
                solver.set_size(size)
                self.assertEqual(solver.solve(), ["no solution."])
                self.assertIsNone(solver.last_solution)
                self.assertEqual(solver.solves, 1)
                self.assertEqual(solver.solutions_found, 0)
                self.assertEqual(solver.solve(), ["no solution."])

    def test_first_solution_is_lexicographically_smallest(self) -> None:
        for size in range(1, 9):
            solver = NQueens()
            solver.set_size(size)
            if size in (2, 3):
                continue
            solver.solve()
            listed = solver.list_solutions(1000)
            self.assertEqual(listed[0], format_solution(solver.last_solution))
            self.assertEqual(solver.last_solution, [int(x) for x in listed[0][1:-1].split(", ")])

    def test_no_solution_clears_previous_last_solution(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.solve()
        self.assertIsNotNone(solver.last_solution)
        solver.set_size(3)
        self.assertIsNone(solver.last_solution)
        solver.set_size(4)
        solver.solve()
        solver.place(0, 0)
        self.assertIsNone(solver.last_solution)
        self.assertEqual(solver.solve(), ["no solution."])
        self.assertIsNone(solver.last_solution)

    def test_oeis_counts(self) -> None:
        for size, expected in OEIS_A000170.items():
            with self.subTest(size=size):
                solver = NQueens()
                solver.set_size(size)
                self.assertEqual(solver.count(), [str(expected)])
                self.assertEqual(solver.counts, 1)
                self.assertEqual(solver.solutions_found, expected)

    def test_list_all_4(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        self.assertEqual(solver.list_solutions(10), ["[1, 3, 0, 2]", "[2, 0, 3, 1]"])
        self.assertEqual(solver.lists, 1)
        self.assertEqual(solver.solutions_found, 2)
        self.assertIsNone(solver.last_solution)

    def test_list_limit_stops_search(self) -> None:
        solver = NQueens()
        solver.set_size(8)
        listed = solver.list_solutions(5)
        self.assertEqual(len(listed), 5)
        self.assertEqual(solver.solutions_found, 5)
        self.assertEqual(listed[0], "[0, 4, 7, 5, 2, 6, 1, 3]")
        # Stopping early visits fewer nodes than counting all 92 solutions.
        early_nodes = solver.nodes_visited
        solver.count()
        self.assertGreater(solver.nodes_visited - early_nodes, early_nodes)

    def test_list_empty_when_unsolvable(self) -> None:
        solver = NQueens()
        solver.set_size(3)
        self.assertEqual(solver.list_solutions(10), [])
        self.assertEqual(solver.lists, 1)
        self.assertEqual(solver.solutions_found, 0)

    def test_every_solution_valid(self) -> None:
        for size in (1, 4, 5, 6, 7):
            with self.subTest(size=size):
                solver = NQueens()
                solver.set_size(size)
                listed = solver.list_solutions(1000)
                self.assertEqual(len(listed), OEIS_A000170[size])
                parsed = []
                for text in listed:
                    solution = [int(x) for x in text[1:-1].split(", ")]
                    self.assertTrue(is_valid_solution(solution, size), text)
                    parsed.append(tuple(solution))
                self.assertEqual(parsed, sorted(parsed))
                self.assertEqual(len(set(parsed)), len(parsed))

    def test_count_limit(self) -> None:
        solver = NQueens()
        solver.set_size(COUNT_LIMIT + 1)
        with self.assertRaises(SolverError) as caught:
            solver.count()
        self.assertEqual(
            str(caught.exception),
            f"board size {COUNT_LIMIT + 1} exceeds the count limit of {COUNT_LIMIT}.",
        )
        self.assertEqual(solver.counts, 0)
        self.assertEqual(solver.nodes_visited, 0)
        # 13 is allowed and matches OEIS A000170.
        solver.set_size(13)
        self.assertEqual(solver.count(), ["73712"])

    def test_solve_and_list_16(self) -> None:
        solver = NQueens()
        solver.set_size(16)
        lines = solver.solve()
        solution = [int(x) for x in lines[0][1:-1].split(", ")]
        self.assertTrue(is_valid_solution(solution, 16))
        self.assertEqual(len(lines), 17)
        listed = solver.list_solutions(3)
        self.assertEqual(listed[0], lines[0])
        self.assertEqual(len(listed), 3)


class FixedQueenTests(unittest.TestCase):
    def test_place_and_solve(self) -> None:
        solver = NQueens()
        solver.set_size(8)
        solver.place(0, 4)
        solver.place(2, 1)
        self.assertEqual(solver.fixed_count, 2)
        lines = solver.solve()
        solution = [int(x) for x in lines[0][1:-1].split(", ")]
        self.assertTrue(is_valid_solution(solution, 8))
        self.assertEqual(solution[0], 4)
        self.assertEqual(solution[2], 1)
        self.assertEqual(solution, [4, 6, 1, 3, 7, 0, 2, 5])

    def test_place_errors(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.place(1, 2)
        with self.assertRaises(SolverError) as caught:
            solver.place(1, 2)
        self.assertEqual(str(caught.exception), "a queen is already fixed at (1, 2).")
        for row, column in ((1, 0), (0, 2), (0, 1), (3, 0), (2, 1), (0, 3)):
            with self.subTest(row=row, column=column):
                with self.assertRaises(SolverError) as caught:
                    solver.place(row, column)
                self.assertTrue(
                    str(caught.exception).startswith("queen at (")
                    and "conflicts with fixed queen at (1, 2)." in str(caught.exception)
                )
        with self.assertRaises(SolverError) as caught:
            solver.place(4, 0)
        self.assertEqual(
            str(caught.exception), "position (4, 0) is outside the 4 x 4 board."
        )
        with self.assertRaises(SolverError) as caught:
            solver.place(0, 9)
        self.assertEqual(
            str(caught.exception), "position (0, 9) is outside the 4 x 4 board."
        )

    def test_conflict_reports_first_fixed_queen_in_row_order(self) -> None:
        solver = NQueens()
        solver.set_size(8)
        solver.place(5, 2)
        solver.place(1, 7)
        with self.assertRaises(SolverError) as caught:
            solver.place(5, 7)
        self.assertEqual(
            str(caught.exception),
            "queen at (5, 7) conflicts with fixed queen at (1, 7).",
        )

    def test_remove(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.place(0, 1)
        solver.remove(0, 1)
        self.assertEqual(solver.fixed_count, 0)
        with self.assertRaises(SolverError) as caught:
            solver.remove(0, 1)
        self.assertEqual(str(caught.exception), "no fixed queen at (0, 1).")
        with self.assertRaises(SolverError) as caught:
            solver.remove(4, 0)
        self.assertEqual(
            str(caught.exception), "position (4, 0) is outside the 4 x 4 board."
        )

    def test_size_clears_fixed_queens_and_last_solution(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.place(0, 1)
        solver.solve()
        solver.set_size(4)
        self.assertEqual(solver.fixed_count, 0)
        self.assertIsNone(solver.last_solution)

    def test_clear_resets_board_keeps_counters(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.place(0, 1)
        solver.solve()
        solver.count()
        operations_snapshot = (
            solver.solves, solver.counts, solver.lists, solver.nodes_visited,
            solver.placements, solver.backtracks, solver.constraint_checks,
            solver.solutions_found,
        )
        solver.clear()
        self.assertEqual(solver.size, DEFAULT_SIZE)
        self.assertEqual(solver.fixed_count, 0)
        self.assertIsNone(solver.last_solution)
        self.assertEqual(
            (
                solver.solves, solver.counts, solver.lists, solver.nodes_visited,
                solver.placements, solver.backtracks, solver.constraint_checks,
                solver.solutions_found,
            ),
            operations_snapshot,
        )

    def test_fixed_partial_board_no_solution(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.place(0, 0)
        self.assertEqual(solver.solve(), ["no solution."])
        self.assertEqual(solver.count(), ["0"])

    def test_fixed_queens_respected_by_list_and_count(self) -> None:
        solver = NQueens()
        solver.set_size(6)
        solver.place(0, 1)
        listed = solver.list_solutions(1000)
        self.assertEqual(listed, ["[1, 3, 5, 0, 2, 4]"])
        solution = [int(x) for x in listed[0][1:-1].split(", ")]
        self.assertTrue(is_valid_solution(solution, 6, {0: 1}), listed[0])
        self.assertEqual(solver.count(), ["1"])

    def test_fixed_all_rows(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        for row, column in enumerate([2, 0, 3, 1]):
            solver.place(row, column)
        self.assertEqual(solver.fixed_count, 4)
        self.assertEqual(solver.solve(), [
            "[2, 0, 3, 1]",
            ". . Q .",
            "Q . . .",
            ". . . Q",
            ". Q . .",
        ])
        self.assertEqual(solver.count(), ["1"])

    def test_fixed_queen_on_unsolvable_size(self) -> None:
        solver = NQueens()
        solver.set_size(3)
        solver.place(0, 0)
        self.assertEqual(solver.solve(), ["no solution."])
        self.assertEqual(solver.nodes_visited, 7)
        self.assertEqual(solver.placements, 2)
        self.assertEqual(solver.backtracks, 2)
        self.assertEqual(solver.constraint_checks, 14)

    def test_dump(self) -> None:
        solver = NQueens()
        self.assertEqual(solver.dump_lines()[0], "size: 8")
        self.assertEqual(solver.dump_lines()[1], "fixed: []")
        self.assertEqual(len(solver.dump_lines()), 3 + 8)
        solver.set_size(4)
        solver.place(2, 1)
        solver.place(0, 0)
        self.assertEqual(
            solver.dump_lines(),
            [
                "size: 4",
                "fixed: [(0, 0), (2, 1)]",
                "board:",
                "Q . . .",
                ". . . .",
                ". Q . .",
                ". . . .",
            ],
        )
        # dump is read-only: no counters move.
        self.assertEqual(
            (solver.solves, solver.counts, solver.lists, solver.nodes_visited),
            (0, 0, 0, 0),
        )

    def test_formatting_helpers(self) -> None:
        self.assertEqual(format_solution([1, 3, 0, 2]), "[1, 3, 0, 2]")
        self.assertEqual(format_solution([0]), "[0]")
        self.assertEqual(format_board([0]), ["Q"])
        self.assertEqual(
            format_board([1, 3, 0, 2]),
            [". Q . .", ". . . Q", "Q . . .", ". . Q ."],
        )


class DeterminismTests(unittest.TestCase):
    def test_counters_repeat_exactly(self) -> None:
        def snapshot():
            solver = NQueens()
            solver.set_size(6)
            solver.solve()
            solver.count()
            solver.list_solutions(7)
            return (
                solver.nodes_visited, solver.placements, solver.backtracks,
                solver.constraint_checks, solver.solutions_found,
            )

        self.assertEqual(snapshot(), snapshot())

    def test_known_4_queens_counter_values(self) -> None:
        solver = NQueens()
        solver.set_size(4)
        solver.count()
        # Exhaustive search of the 4 x 4 board.
        self.assertEqual(solver.nodes_visited, 60)
        self.assertEqual(solver.placements, 16)
        self.assertEqual(solver.backtracks, 14)
        self.assertEqual(solver.constraint_checks, 115)
        self.assertEqual(solver.solutions_found, 2)

    def test_known_2_queens_counter_values(self) -> None:
        solver = NQueens()
        solver.set_size(2)
        solver.count()
        self.assertEqual(solver.nodes_visited, 6)
        self.assertEqual(solver.placements, 2)
        self.assertEqual(solver.backtracks, 2)
        self.assertEqual(solver.constraint_checks, 13)
        self.assertEqual(solver.solutions_found, 0)

    def test_full_count_backtracks_less_than_placements(self) -> None:
        solver = NQueens()
        solver.set_size(8)
        solver.count()
        self.assertLess(solver.backtracks, solver.placements)
        self.assertLess(solver.constraint_checks, 3 * solver.nodes_visited)
        self.assertGreaterEqual(solver.constraint_checks, solver.nodes_visited)


if __name__ == "__main__":
    unittest.main()
