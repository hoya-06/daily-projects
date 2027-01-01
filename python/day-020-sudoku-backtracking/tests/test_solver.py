"""Tests for the Sudoku solver: givens, candidates, search and counters."""

from __future__ import annotations

import random
import unittest
from typing import Dict, List, Optional, Tuple

from sudokuops.errors import SolverError
from sudokuops.solver import (
    BOX_COUNT,
    BORDER,
    CELL_COUNT,
    DEFAULT_COUNT_LIMIT,
    GRID,
    MAX_COUNT_LIMIT,
    Sudoku,
    box_index,
    format_grid,
    format_solution,
)

EASY = "530070000600195000098000060800060003400803001700020006060000280000419005000080079"
HARD1 = "009748000700000000020109000007000240064010590098000300000803020000000006000275900"
HARD2 = "800000000003600000070090200050007000000045700000100030001000068008500010090000400"
UNSAT = "054678912672195348198342567809761423426853791713924856961537284287419635345286179"
MULTI2 = "534008912672195348198342567859001423426853791713924856961537284287419635345286179"
SOLVED = "534678912672195348198342567859761423426853791713924856961537284287419635345286179"
SOLVED_HARD1 = "519748632783652419426139875357986241264317598198524367975863124832491756641275983"
SOLVED_HARD2 = "812753649943682175675491283154237896369845721287169534521974368438526917796318452"


def digits_of(puzzle: str) -> List[int]:
    return [0 if char in "0." else int(char) for char in puzzle]


def make_solver(puzzle: str, assert_conflict_free: bool = True) -> Sudoku:
    solver = Sudoku()
    if assert_conflict_free:
        solver.load_puzzle(digits_of(puzzle))
        return solver
    solver.given = digits_of(puzzle)
    return solver


def is_valid_solution(board: List[int], givens: Optional[List[int]] = None) -> bool:
    """Checks a completed board: every unit holds 1..9 once and givens match."""
    if len(board) != CELL_COUNT or any(digit < 1 or digit > 9 for digit in board):
        return False
    if givens is not None:
        for index in range(CELL_COUNT):
            if givens[index] != 0 and givens[index] != board[index]:
                return False
    for row in range(GRID):
        if sorted(board[row * GRID:(row + 1) * GRID]) != list(range(1, 10)):
            return False
    for col in range(GRID):
        if sorted(board[col + row * GRID] for row in range(GRID)) != list(range(1, 10)):
            return False
    for box in range(BOX_COUNT):
        rows = (box // 3) * 3
        cols = (box % 3) * 3
        cells = [board[(rows + dr) * GRID + cols + dc] for dr in range(3) for dc in range(3)]
        if sorted(cells) != list(range(1, 10)):
            return False
    return True


def recursive_reference(givens: List[int], limit: Optional[int]):
    """Independent recursive solver with the same counter rules.

    Returns ``(first_solution, found, capped, counters)`` where ``counters``
    holds ``nodes``, ``placements``, ``backtracks`` and ``checks``.
    """
    row_used = [set() for _ in range(GRID)]
    col_used = [set() for _ in range(GRID)]
    box_used = [set() for _ in range(BOX_COUNT)]
    empties: List[Tuple[int, int, int]] = []
    for index in range(CELL_COUNT):
        odd = givens[index]
        row, col = divmod(index, GRID)
        box = box_index(row, col)
        if odd == 0:
            empties.append((row, col, box))
        else:
            row_used[row].add(odd)
            col_used[col].add(odd)
            box_used[box].add(odd)

    counters = {"nodes": 0, "placements": 0, "backtracks": 0, "checks": 0, "found": 0}
    chosen = [0] * len(empties)
    first: Optional[List[int]] = None
    capped = False
    solved = 0

    def fill(k: int) -> bool:
        nonlocal first, capped, solved
        if k == len(empties):
            counters["found"] += 1
            board = givens[:]
            for index, (row, col, _) in enumerate(empties):
                board[row * GRID + col] = chosen[index]
            if first is None:
                first = board
            solved += 1
            if limit is not None and counters["found"] >= limit:
                capped = True
                return True
            return False
        row, col, box = empties[k]
        for digit in range(1, 10):
            counters["nodes"] += 1
            counters["checks"] += 1
            if digit in row_used[row]:
                continue
            counters["checks"] += 1
            if digit in col_used[col]:
                continue
            counters["checks"] += 1
            if digit in box_used[box]:
                continue
            row_used[row].add(digit)
            col_used[col].add(digit)
            box_used[box].add(digit)
            chosen[k] = digit
            counters["placements"] += 1
            stop = fill(k + 1)
            row_used[row].remove(digit)
            col_used[col].remove(digit)
            box_used[box].remove(digit)
            chosen[k] = 0
            if stop:
                return True
        if k > 0:
            counters["backtracks"] += 1
        return False

    if not empties:
        cap = limit is not None and 1 >= limit
        return list(givens), 1, cap, {
            "nodes": 0, "placements": 0, "backtracks": 0, "checks": 0, "found": 1,
        }
    fill(0)
    return first, counters["found"], capped, counters


def random_solution(rng: random.Random) -> List[int]:
    """Builds a random valid complete grid by shuffling a base pattern."""
    base = [
        [((row * 3 + row // 3 + col) % 9) + 1 for col in range(9)]
        for row in range(9)
    ]
    digits = list(range(1, 10))
    rng.shuffle(digits)
    grid = [[digits[cell - 1] for cell in row] for row in base]
    bands = [0, 1, 2]
    rng.shuffle(bands)
    row_order: List[int] = []
    for band in bands:
        rows = [band * 3, band * 3 + 1, band * 3 + 2]
        rng.shuffle(rows)
        row_order.extend(rows)
    stacks = [0, 1, 2]
    rng.shuffle(stacks)
    col_order: List[int] = []
    for stack in stacks:
        cols = [stack * 3, stack * 3 + 1, stack * 3 + 2]
        rng.shuffle(cols)
        col_order.extend(cols)
    result: List[int] = []
    for row in row_order:
        for col in col_order:
            result.append(grid[row][col])
    return result


def random_puzzle(rng: random.Random, solution: List[int]) -> List[int]:
    clue_count = rng.randint(34, 54)
    kept = set(rng.sample(range(CELL_COUNT), clue_count))
    return [solution[i] if i in kept else 0 for i in range(CELL_COUNT)]


class BoardBasicsTests(unittest.TestCase):
    def test_constants(self) -> None:
        self.assertEqual(GRID, 9)
        self.assertEqual(CELL_COUNT, 81)
        self.assertEqual(BOX_COUNT, 9)
        self.assertEqual(DEFAULT_COUNT_LIMIT, 1000)
        self.assertEqual(MAX_COUNT_LIMIT, 10000)

    def test_box_index(self) -> None:
        self.assertEqual(box_index(0, 0), 0)
        self.assertEqual(box_index(0, 2), 0)
        self.assertEqual(box_index(0, 3), 1)
        self.assertEqual(box_index(3, 0), 3)
        self.assertEqual(box_index(4, 5), 4)
        self.assertEqual(box_index(8, 8), 8)
        self.assertEqual(box_index(6, 7), 8)

    def test_defaults(self) -> None:
        solver = Sudoku()
        self.assertEqual(solver.given_count, 0)
        self.assertEqual(solver.empty_cells, 81)
        self.assertIsNone(solver.last_solution)
        self.assertEqual(solver.solves, 0)
        self.assertEqual(solver.counts, 0)
        self.assertEqual(solver.nodes_visited, 0)
        self.assertEqual(solver.placements, 0)
        self.assertEqual(solver.backtracks, 0)
        self.assertEqual(solver.constraint_checks, 0)
        self.assertEqual(solver.solutions_found, 0)

    def test_format_grid_empty(self) -> None:
        lines = format_grid([0] * CELL_COUNT)
        self.assertEqual(len(lines), 13)
        self.assertEqual(lines[0], BORDER)
        self.assertEqual(lines[4], BORDER)
        self.assertEqual(lines[8], BORDER)
        self.assertEqual(lines[12], BORDER)
        self.assertEqual(lines[1], "| . . . | . . . | . . . |")
        self.assertEqual(lines[11], "| . . . | . . . | . . . |")

    def test_format_grid_solution(self) -> None:
        lines = format_grid(digits_of(SOLVED))
        self.assertEqual(lines[0], "+-------+-------+-------+")
        self.assertEqual(lines[1], "| 5 3 4 | 6 7 8 | 9 1 2 |")
        self.assertEqual(lines[2], "| 6 7 2 | 1 9 5 | 3 4 8 |")
        self.assertEqual(lines[4], "+-------+-------+-------+")
        self.assertEqual(lines[11], "| 3 4 5 | 2 8 6 | 1 7 9 |")
        self.assertEqual(lines[12], "+-------+-------+-------+")

    def test_format_solution(self) -> None:
        self.assertEqual(format_solution(digits_of(SOLVED)), SOLVED)

    def test_set_and_unset(self) -> None:
        solver = Sudoku()
        solver.set_cell(0, 0, 5)
        solver.set_cell(4, 7, 9)
        self.assertEqual(solver.given_count, 2)
        self.assertEqual(solver.empty_cells, 79)
        self.assertEqual(solver.given[0], 5)
        self.assertEqual(solver.given[4 * 9 + 7], 9)
        solver.unset_cell(0, 0)
        self.assertEqual(solver.given_count, 1)
        self.assertEqual(solver.given[0], 0)
        with self.assertRaises(SolverError) as caught:
            solver.unset_cell(0, 0)
        self.assertEqual(str(caught.exception), "no given at (0, 0).")

    def test_set_duplicate_rejected_even_same_value(self) -> None:
        solver = Sudoku()
        solver.set_cell(2, 3, 7)
        for value in (7, 1):
            with self.assertRaises(SolverError) as caught:
                solver.set_cell(2, 3, value)
            self.assertEqual(str(caught.exception), "a given is already set at (2, 3).")
        self.assertEqual(solver.given[2 * 9 + 3], 7)

    def test_set_conflict_row_col_box(self) -> None:
        solver = Sudoku()
        solver.set_cell(0, 0, 5)
        with self.assertRaises(SolverError) as caught:
            solver.set_cell(0, 8, 5)
        self.assertEqual(
            str(caught.exception), "given at (0, 8) conflicts with given at (0, 0)."
        )
        with self.assertRaises(SolverError) as caught:
            solver.set_cell(8, 0, 5)
        self.assertEqual(
            str(caught.exception), "given at (8, 0) conflicts with given at (0, 0)."
        )
        with self.assertRaises(SolverError) as caught:
            solver.set_cell(1, 1, 5)
        self.assertEqual(
            str(caught.exception), "given at (1, 1) conflicts with given at (0, 0)."
        )
        self.assertEqual(solver.given_count, 1)

    def test_set_conflict_reports_first_in_row_major_order(self) -> None:
        solver = make_solver(EASY)
        # Value 5 sits at (0,0); setting 5 at (1,2) (same box, and row 1 has a
        # 5 at (1,5)) names (0,0), the first conflicting given in row-major order.
        with self.assertRaises(SolverError) as caught:
            solver.set_cell(1, 2, 5)
        self.assertEqual(
            str(caught.exception), "given at (1, 2) conflicts with given at (0, 0)."
        )
        # (5,5) conflicts with (1,5) in column and (5,1) in row; the first
        # conflicting given in row-major order is (1,5).
        solver = Sudoku()
        solver.set_cell(1, 5, 4)
        solver.set_cell(5, 1, 4)
        with self.assertRaises(SolverError) as caught:
            solver.set_cell(5, 5, 4)
        self.assertEqual(
            str(caught.exception), "given at (5, 5) conflicts with given at (1, 5)."
        )

    def test_load_puzzle_replaces_board(self) -> None:
        solver = Sudoku()
        solver.set_cell(0, 0, 1)
        solver.load_puzzle(digits_of(EASY))
        self.assertEqual(solver.given_count, 30)
        self.assertEqual(solver.empty_cells, 51)
        self.assertEqual(solver.given, digits_of(EASY))

    def test_load_puzzle_conflict_runtime_error(self) -> None:
        solver = Sudoku()
        solver.set_cell(0, 0, 1)
        # Row 0 has two 5s: (0,0) and (0,8).
        bad = list(digits_of(EASY))
        bad[8] = 5
        with self.assertRaises(SolverError) as caught:
            solver.load_puzzle(bad)
        self.assertEqual(
            str(caught.exception), "given at (0, 8) conflicts with given at (0, 0)."
        )
        # The failed load leaves the previous board untouched.
        self.assertEqual(solver.given_count, 1)
        self.assertEqual(solver.given[0], 1)

    def test_load_puzzle_conflict_box_and_column(self) -> None:
        solver = Sudoku()
        bad = [0] * CELL_COUNT
        bad[0] = 7
        bad[1 * 9 + 2] = 7  # same box as (0,0)
        with self.assertRaises(SolverError) as caught:
            solver.load_puzzle(bad)
        self.assertEqual(
            str(caught.exception), "given at (1, 2) conflicts with given at (0, 0)."
        )
        bad = [0] * CELL_COUNT
        bad[0] = 7
        bad[8 * 9 + 0] = 7  # same column
        with self.assertRaises(SolverError) as caught:
            solver.load_puzzle(bad)
        self.assertEqual(
            str(caught.exception), "given at (8, 0) conflicts with given at (0, 0)."
        )

    def test_clear_keeps_counters(self) -> None:
        solver = make_solver(EASY)
        solver.solve()
        before = solver.nodes_visited
        solver.clear()
        self.assertEqual(solver.given_count, 0)
        self.assertIsNone(solver.last_solution)
        self.assertEqual(solver.nodes_visited, before)
        self.assertEqual(solver.solves, 1)

    def test_dump_lines(self) -> None:
        solver = make_solver(EASY)
        lines = solver.dump_lines()
        self.assertEqual(lines[0], "givens: 30")
        self.assertEqual(lines[1], "empty: 51")
        self.assertEqual(lines[2], "board:")
        self.assertEqual(lines[3], "+-------+-------+-------+")
        self.assertEqual(lines[4], "| 5 3 . | . 7 . | . . . |")
        self.assertEqual(lines[15], "+-------+-------+-------+")
        self.assertEqual(len(lines), 16)


class CandidatesTests(unittest.TestCase):
    def test_empty_board_all_digits(self) -> None:
        solver = Sudoku()
        for row, col in ((0, 0), (4, 4), (8, 8)):
            self.assertEqual(solver.candidates(row, col), list(range(1, 10)))

    def test_given_cell_reports_itself(self) -> None:
        solver = make_solver(EASY)
        self.assertEqual(solver.candidates(0, 0), [5])
        self.assertEqual(solver.candidates(0, 1), [3])
        self.assertEqual(solver.candidates(8, 4), [8])

    def test_easy_candidates(self) -> None:
        solver = make_solver(EASY)
        # (0,2): row has 5,3,7; col has 8; box has 6,9,8 -> [1, 2, 4].
        self.assertEqual(solver.candidates(0, 2), [1, 2, 4])
        self.assertEqual(solver.candidates(0, 3), [2, 6])
        self.assertEqual(solver.candidates(4, 0), [4])

    def test_no_candidates(self) -> None:
        solver = make_solver(UNSAT)
        self.assertEqual(solver.candidates(0, 0), [])

    def test_single_candidate(self) -> None:
        # SOLVED with (0,0) cleared: only 5 can go back in.
        board = digits_of(SOLVED)
        board[0] = 0
        solver = Sudoku()
        solver.load_puzzle(board)
        self.assertEqual(solver.candidates(0, 0), [5])

    def test_candidates_is_read_only(self) -> None:
        solver = make_solver(EASY)
        solver.candidates(0, 2)
        self.assertEqual(solver.nodes_visited, 0)
        self.assertEqual(solver.constraint_checks, 0)
        self.assertEqual(solver.operations if hasattr(solver, "operations") else 0, 0)

    def test_candidates_after_set_and_unset(self) -> None:
        solver = Sudoku()
        solver.set_cell(0, 0, 1)
        self.assertEqual(solver.candidates(0, 1), list(range(2, 10)))
        self.assertEqual(solver.candidates(1, 0), list(range(2, 10)))
        self.assertEqual(solver.candidates(1, 1), list(range(2, 10)))
        self.assertEqual(solver.candidates(0, 3), list(range(2, 10)))
        solver.unset_cell(0, 0)
        self.assertEqual(solver.candidates(0, 1), list(range(1, 10)))


class SolveTests(unittest.TestCase):
    def test_solve_easy(self) -> None:
        solver = make_solver(EASY)
        lines = solver.solve()
        self.assertEqual(lines, format_grid(digits_of(SOLVED)))
        self.assertEqual(solver.last_solution, SOLVED)
        self.assertEqual(solver.solves, 1)
        self.assertEqual(solver.counts, 0)
        self.assertEqual(solver.solutions_found, 1)
        self.assertEqual(solver.nodes_visited, 37652)
        self.assertEqual(solver.placements, 4208)
        self.assertEqual(solver.backtracks, 4157)
        self.assertEqual(solver.constraint_checks, 54788)
        self.assertLessEqual(solver.nodes_visited, solver.constraint_checks)
        self.assertLessEqual(solver.constraint_checks, 3 * solver.nodes_visited)

    def test_solve_hard1(self) -> None:
        solver = make_solver(HARD1)
        lines = solver.solve()
        self.assertEqual(solver.last_solution, SOLVED_HARD1)
        self.assertTrue(is_valid_solution(digits_of(SOLVED_HARD1), digits_of(HARD1)))
        self.assertEqual(lines[0], BORDER)
        self.assertEqual(lines[-1], BORDER)
        self.assertEqual(len(lines), 13)
        self.assertEqual(solver.nodes_visited, 121524)

    def test_solve_hard2(self) -> None:
        solver = make_solver(HARD2)
        solver.solve()
        self.assertEqual(solver.last_solution, SOLVED_HARD2)
        self.assertTrue(is_valid_solution(digits_of(SOLVED_HARD2), digits_of(HARD2)))
        self.assertEqual(solver.nodes_visited, 445778)
        self.assertLessEqual(solver.nodes_visited, solver.constraint_checks)
        self.assertLessEqual(solver.constraint_checks, 3 * solver.nodes_visited)

    def test_solve_empty_board_is_lexicographically_smallest(self) -> None:
        solver = Sudoku()
        lines = solver.solve()
        self.assertEqual(
            solver.last_solution,
            "123456789456789123789123456214365897365897214897214365531642978642978531978531642",
            "first solution of the empty grid must be row-major lexicographically smallest",
        )
        self.assertTrue(is_valid_solution(digits_of(solver.last_solution)))
        self.assertEqual(lines, format_grid(digits_of(solver.last_solution)))
        self.assertEqual(solver.solutions_found, 1)
        self.assertLessEqual(solver.nodes_visited, solver.constraint_checks)
        self.assertLessEqual(solver.constraint_checks, 3 * solver.nodes_visited)

    def test_unsatisfiable(self) -> None:
        solver = make_solver(UNSAT)
        lines = solver.solve()
        self.assertEqual(lines, ["no solution."])
        self.assertIsNone(solver.last_solution)
        self.assertEqual(solver.solves, 1)
        self.assertEqual(solver.solutions_found, 0)
        self.assertEqual(solver.nodes_visited, 9)
        self.assertEqual(solver.placements, 0)
        self.assertEqual(solver.backtracks, 0)
        self.assertEqual(solver.constraint_checks, 10)

    def test_unsatisfiable_count(self) -> None:
        solver = make_solver(UNSAT)
        self.assertEqual(solver.count(DEFAULT_COUNT_LIMIT), ["0 (exact)"])
        self.assertEqual(solver.solutions_found, 0)
        self.assertEqual(solver.counts, 1)

    def test_completed_board(self) -> None:
        solver = make_solver(SOLVED)
        lines = solver.solve()
        self.assertEqual(lines, format_grid(digits_of(SOLVED)))
        self.assertEqual(solver.last_solution, SOLVED)
        self.assertEqual(solver.nodes_visited, 0)
        self.assertEqual(solver.placements, 0)
        self.assertEqual(solver.backtracks, 0)
        self.assertEqual(solver.constraint_checks, 0)
        self.assertEqual(solver.solutions_found, 1)

    def test_completed_board_count(self) -> None:
        solver = make_solver(SOLVED)
        self.assertEqual(solver.count(DEFAULT_COUNT_LIMIT), ["1 (exact)"])
        self.assertEqual(solver.count(1), ["1 (capped)"])
        self.assertEqual(solver.counts, 2)
        self.assertEqual(solver.solutions_found, 2)

    def test_count_exact_and_capped(self) -> None:
        solver = make_solver(EASY)
        self.assertEqual(solver.count(DEFAULT_COUNT_LIMIT), ["1 (exact)"])
        self.assertEqual(solver.solutions_found, 1)
        self.assertEqual(solver.nodes_visited, 41679)

        solver = make_solver(MULTI2)
        self.assertEqual(solver.count(100), ["2 (exact)"])
        self.assertEqual(solver.solutions_found, 2)
        solver.count(1)

    def test_count_cap_stops_search(self) -> None:
        solver = make_solver(MULTI2)
        self.assertEqual(solver.count(1), ["1 (capped)"])
        self.assertEqual(solver.solutions_found, 1)
        solver2 = make_solver(MULTI2)
        self.assertEqual(solver2.count(2), ["2 (capped)"])
        self.assertEqual(solver2.solutions_found, 2)
        solver3 = make_solver(MULTI2)
        self.assertEqual(solver3.count(3), ["2 (exact)"])
        self.assertEqual(solver3.solutions_found, 2)
        self.assertLess(solver.nodes_visited, solver3.nodes_visited)

    def test_count_empty_grid_capped(self) -> None:
        solver = Sudoku()
        self.assertEqual(solver.count(5), ["5 (capped)"])
        self.assertEqual(solver.solutions_found, 5)
        self.assertEqual(solver.solves, 0)
        self.assertEqual(solver.counts, 1)
        self.assertIsNone(solver.last_solution)
        self.assertLessEqual(solver.nodes_visited, solver.constraint_checks)
        self.assertLessEqual(solver.constraint_checks, 3 * solver.nodes_visited)

    def test_no_solution_clears_previous_last_solution(self) -> None:
        solver = make_solver(EASY)
        solver.solve()
        self.assertIsNotNone(solver.last_solution)
        solver.load_puzzle(digits_of(UNSAT))
        self.assertIsNone(solver.last_solution)
        solver.solve()
        self.assertIsNone(solver.last_solution)

    def test_board_change_resets_last_solution(self) -> None:
        solver = make_solver(EASY)
        solver.solve()
        self.assertEqual(solver.last_solution, SOLVED)
        solver.set_cell(0, 2, 4)
        self.assertIsNone(solver.last_solution)
        solver.solve()
        self.assertIsNotNone(solver.last_solution)
        solver.unset_cell(0, 2)
        self.assertIsNone(solver.last_solution)
        solver.solve()
        solver.clear()
        self.assertIsNone(solver.last_solution)
        solver.solve()
        self.assertIsNotNone(solver.last_solution)
        solver.load_puzzle(digits_of(EASY))
        self.assertIsNone(solver.last_solution)

    def test_counters_are_cumulative(self) -> None:
        solver = make_solver(EASY)
        solver.solve()
        first_nodes = solver.nodes_visited
        solver.count(1000)
        self.assertGreater(solver.nodes_visited, first_nodes)
        self.assertEqual(solver.solves, 1)
        self.assertEqual(solver.counts, 1)
        self.assertEqual(solver.solutions_found, 2)

    def test_multi_solution_first_is_lexicographically_smallest(self) -> None:
        solver = make_solver(MULTI2)
        solver.solve()
        first = solver.last_solution
        self.assertIsNotNone(first)
        self.assertTrue(is_valid_solution(digits_of(first), digits_of(MULTI2)))
        # The four blank cells (0,3),(0,4),(3,3),(3,4) form a deadly
        # rectangle holding 6 and 7, so there are exactly two solutions;
        # the smaller digit at the first empty cell (0,3) wins.
        self.assertEqual(first, SOLVED)
        self.assertEqual(first[3], "6")
        self.assertEqual(first[4], "7")
        self.assertEqual(first[3 * 9 + 3], "7")
        self.assertEqual(first[3 * 9 + 4], "6")
        self.assertEqual(solver.nodes_visited, 26)

    def test_reset_after_clear_and_reuse(self) -> None:
        solver = make_solver(EASY)
        solver.solve()
        solver.clear()
        self.assertEqual(solver.given_count, 0)
        solver.set_cell(0, 0, 1)
        solver.solve()
        self.assertTrue(is_valid_solution(digits_of(solver.last_solution), solver.given))
        self.assertEqual(solver.solves, 2)


class ReferenceParityTests(unittest.TestCase):
    def assert_parity(self, givens: List[int], count_limit: int = 20) -> None:
        solver = Sudoku()
        solver.load_puzzle(givens)
        solver.solve()
        ref_first, ref_found, _, ref_counters = recursive_reference(givens, limit=1)
        self.assertEqual(
            solver.last_solution,
            None if ref_first is None else format_solution(ref_first),
        )
        self.assertEqual(solver.nodes_visited, ref_counters["nodes"])
        self.assertEqual(solver.placements, ref_counters["placements"])
        self.assertEqual(solver.backtracks, ref_counters["backtracks"])
        self.assertEqual(solver.constraint_checks, ref_counters["checks"])
        self.assertEqual(solver.solutions_found, ref_found)
        if ref_first is not None:
            self.assertTrue(is_valid_solution(ref_first, givens))

        solver2 = Sudoku()
        solver2.load_puzzle(givens)
        solver2.count(count_limit)
        _, ref_count, ref_capped, ref2 = recursive_reference(givens, limit=count_limit)
        self.assertEqual(solver2.nodes_visited, ref2["nodes"])
        self.assertEqual(solver2.placements, ref2["placements"])
        self.assertEqual(solver2.backtracks, ref2["backtracks"])
        self.assertEqual(solver2.constraint_checks, ref2["checks"])
        self.assertEqual(solver2.solutions_found, ref_count)
        self.assertLessEqual(solver2.nodes_visited, solver2.constraint_checks)
        self.assertLessEqual(solver2.constraint_checks, 3 * solver2.nodes_visited)

    def test_fixed_puzzles_parity(self) -> None:
        for name, puzzle in (
            ("easy", EASY),
            ("hard1", HARD1),
            ("unsat", UNSAT),
            ("multi2", MULTI2),
        ):
            with self.subTest(puzzle=name):
                self.assert_parity(digits_of(puzzle))
        almost = digits_of(SOLVED)
        almost[40] = 0
        self.assert_parity(almost)

    def test_reference_counts(self) -> None:
        _, found, capped, counters = recursive_reference(digits_of(EASY), limit=1000)
        self.assertEqual((found, capped), (1, False))
        self.assertEqual(counters["found"], 1)
        _, found, capped, _ = recursive_reference(digits_of(UNSAT), limit=1000)
        self.assertEqual((found, capped), (0, False))
        _, found, capped, counters = recursive_reference(digits_of(MULTI2), limit=1000)
        self.assertEqual((found, capped), (2, False))
        self.assertEqual(counters["nodes"], 63)
        _, found, capped, _ = recursive_reference([0] * CELL_COUNT, limit=5)
        self.assertEqual((found, capped), (5, True))

    def test_random_puzzles_parity(self) -> None:
        rng = random.Random(20270101)
        for trial in range(60):
            solution = random_solution(rng)
            self.assertTrue(is_valid_solution(solution))
            puzzle = random_puzzle(rng, solution)
            with self.subTest(trial=trial):
                self.assert_parity(puzzle, count_limit=rng.choice([5, 10, 20]))

    def test_random_puzzles_second_solution_order(self) -> None:
        rng = random.Random(4242)
        for trial in range(20):
            solution = random_solution(rng)
            givens = random_puzzle(rng, solution)
            solver = Sudoku()
            solver.load_puzzle(givens)
            solver.solve()
            first = solver.last_solution
            solver2 = Sudoku()
            solver2.load_puzzle(givens)
            solver2.count(2)
            # With at least one solution, count(2) must find the same first
            # solution or the puzzle has only one; check via reference.
            ref_first, _, _, _ = recursive_reference(givens, limit=1)
            self.assertEqual(first, format_solution(ref_first))
            self.assertTrue(is_valid_solution(digits_of(first), givens))


if __name__ == "__main__":
    unittest.main()
