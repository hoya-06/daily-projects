"""The Sudoku solver: board state, iterative backtracking, counters.

The search is a **hand-written iterative backtracking** walk over an explicit
stack of empty-cell frames, so no recursion depth is ever used:

* the board is a standard ``9 x 9`` Sudoku grid with digits ``1..9`` and
  ``0`` for an empty cell, rows and columns indexed ``0..8``;
* each cell belongs to one ``3 x 3`` box: ``box = (row // 3) * 3 + col // 3``;
* the empty cells are collected in row-major order ``(0,0) .. (8,8)`` and
  named ``cell[0] .. cell[m-1]``; for each empty cell the candidate digits
  are tried in strictly ascending order ``1..9``. Because the walk is
  depth-first in that order, the first solution found is the
  lexicographically smallest row-major digit string;
* constraints are three plain boolean tables — ``row_used[row][digit]``,
  ``col_used[col][digit]`` and ``box_used[box][digit]`` — checked in the
  deterministic short-circuit order **row -> column -> box**, stopping at
  the first conflict.

Deterministic counters (identical in Python, Java and C):

``nodesVisited``
    one per candidate digit examined — every ``(empty cell, digit)`` trial,
    whether rejected or accepted.
``placements``
    one per candidate that passed all three constraint checks and was placed.
``backtracks``
    one per time an empty cell ran out of candidate digits and the search
    stepped back to the previous empty cell (exhausting the first empty cell
    is not counted, and the undo performed right after recording a solution
    is not a step back).
``constraintChecks``
    one per boolean-table lookup: the row check is always counted, the
    column check only when the row was free, and the box check only when both
    earlier checks passed. Hence ``nodesVisited <= constraintChecks <=
    3 * nodesVisited``.
``solutionsFound``
    one per complete solution reached (``solve`` stops at the first one,
    ``count`` stops at its LIMIT).
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import SolverError

#: Side of the grid: the board is always 9 x 9.
GRID = 9

#: Number of cells on the board.
CELL_COUNT = GRID * GRID

#: Number of cells in one 3 x 3 box.
BOX_COUNT = 9

#: Number of solutions ``count`` looks for when no LIMIT is given.
DEFAULT_COUNT_LIMIT = 1000

#: Largest LIMIT accepted by ``count``.
MAX_COUNT_LIMIT = 10000

#: Characters that stand for an empty cell in a puzzle string.
EMPTY_CHARS = "0."

#: Horizontal border of the boxed grid rendering.
BORDER = "+-------+-------+-------+"


def box_index(row: int, col: int) -> int:
    """Returns the 0..8 index of the 3 x 3 box holding ``(row, col)``."""
    return (row // 3) * 3 + col // 3


def format_grid(values: List[int]) -> List[str]:
    """Renders 81 cell values as 13 lines of a boxed 9 x 9 grid.

    A ``0`` cell is shown as ``.``; digits are shown as themselves. Box
    borders separate the three 3 x 3 bands and stacks::

        +-------+-------+-------+
        | 5 3 4 | 6 7 8 | 9 1 2 |
        ...
        +-------+-------+-------+
    """
    lines: List[str] = [BORDER]
    for row in range(GRID):
        if row > 0 and row % 3 == 0:
            lines.append(BORDER)
        cells = [
            str(values[row * GRID + col])
            if values[row * GRID + col] != 0
            else "."
            for col in range(GRID)
        ]
        lines.append(
            "| "
            + " ".join(cells[0:3])
            + " | "
            + " ".join(cells[3:6])
            + " | "
            + " ".join(cells[6:9])
            + " |"
        )
    lines.append(BORDER)
    return lines


def format_solution(values: List[int]) -> str:
    """Formats a full 81-digit solution as one compact string."""
    return "".join(str(digit) for digit in values)


class Sudoku:
    """Board state, givens, cumulative counters and the search."""

    def __init__(self) -> None:
        self.given: List[int] = [0] * CELL_COUNT

        # Cumulative counters (kept across set / unset / puzzle / clear).
        self.solves = 0
        self.counts = 0
        self.nodes_visited = 0
        self.placements = 0
        self.backtracks = 0
        self.constraint_checks = 0
        self.solutions_found = 0

        # Compact 81-digit solution printed by the last successful `solve`.
        self.last_solution: Optional[str] = None

    # -- board configuration ------------------------------------------------

    @property
    def given_count(self) -> int:
        """Number of currently set givens."""
        return sum(1 for value in self.given if value != 0)

    @property
    def empty_cells(self) -> int:
        """Number of currently empty cells."""
        return CELL_COUNT - self.given_count

    def _find_conflict(
        self, row: int, col: int, value: int, board: List[int]
    ) -> Optional[Tuple[int, int]]:
        """Finds the first given in row-major order conflicting with (row, col)."""
        box = box_index(row, col)
        for index in range(CELL_COUNT):
            other = board[index]
            if other != value:
                continue
            other_row, other_col = divmod(index, GRID)
            if other_row == row:
                return other_row, other_col
            if other_col == col:
                return other_row, other_col
            if box_index(other_row, other_col) == box:
                return other_row, other_col
        return None

    def set_cell(self, row: int, col: int, value: int) -> None:
        """``set ROW COL VALUE``: sets a given at (ROW, COL)."""
        index = row * GRID + col
        if self.given[index] != 0:
            raise SolverError(f"a given is already set at ({row}, {col}).")
        conflict = self._find_conflict(row, col, value, self.given)
        if conflict is not None:
            other_row, other_col = conflict
            raise SolverError(
                f"given at ({row}, {col}) conflicts with given at "
                f"({other_row}, {other_col})."
            )
        self.given[index] = value
        self.last_solution = None

    def unset_cell(self, row: int, col: int) -> None:
        """``unset ROW COL``: removes the given at (ROW, COL)."""
        index = row * GRID + col
        if self.given[index] == 0:
            raise SolverError(f"no given at ({row}, {col}).")
        self.given[index] = 0
        self.last_solution = None

    def load_puzzle(self, digits: List[int]) -> None:
        """``puzzle STR``: replaces all givens after checking for conflicts."""
        for index in range(CELL_COUNT):
            value = digits[index]
            if value == 0:
                continue
            row, col = divmod(index, GRID)
            box = box_index(row, col)
            for earlier in range(index):
                other = digits[earlier]
                if other != value:
                    continue
                other_row, other_col = divmod(earlier, GRID)
                if (
                    other_row == row
                    or other_col == col
                    or box_index(other_row, other_col) == box
                ):
                    raise SolverError(
                        f"given at ({row}, {col}) conflicts with given at "
                        f"({other_row}, {other_col})."
                    )
        self.given = list(digits)
        self.last_solution = None

    def clear(self) -> None:
        """``clear``: drops every given; keeps the cumulative counters."""
        self.given = [0] * CELL_COUNT
        self.last_solution = None

    # -- queries ------------------------------------------------------------

    def candidates(self, row: int, col: int) -> List[int]:
        """``candidates ROW COL``: valid digits for the cell, ascending.

        A cell holding a given ``V`` reports ``[V]`` because the given is the
        only digit that can stand there. An empty cell reports every digit
        not yet used in its row, column or box (``[]`` when none).
        """
        index = row * GRID + col
        if self.given[index] != 0:
            return [self.given[index]]
        box = box_index(row, col)
        used = [False] * 10
        for other_col in range(GRID):
            used[self.given[row * GRID + other_col]] = True
        for other_row in range(GRID):
            used[self.given[other_row * GRID + col]] = True
        for other_row in range((row // 3) * 3, (row // 3) * 3 + 3):
            for other_col in range((col // 3) * 3, (col // 3) * 3 + 3):
                used[self.given[other_row * GRID + other_col]] = True
        return [digit for digit in range(1, 10) if not used[digit]]

    def dump_lines(self) -> List[str]:
        """``dump``: read-only view of the givens, empty count and board."""
        lines = [f"givens: {self.given_count}", f"empty: {self.empty_cells}"]
        lines.append("board:")
        lines.extend(format_grid(self.given))
        return lines

    # -- solving ------------------------------------------------------------

    def solve(self) -> List[str]:
        """``solve``: prints the lexicographically first solution, or none."""
        _, _, solutions = self._search(limit=1, collect=True)
        if solutions:
            self.last_solution = format_solution(solutions[0])
            lines = format_grid(solutions[0])
        else:
            self.last_solution = None
            lines = ["no solution."]
        self.solves += 1
        return lines

    def count(self, limit: int) -> List[str]:
        """``count [LIMIT]``: counts solutions up to LIMIT, capped or exact."""
        found, capped, _ = self._search(limit=limit, collect=False)
        self.counts += 1
        suffix = "capped" if capped else "exact"
        return [f"{found} ({suffix})"]

    # -- the iterative backtracking search ----------------------------------

    def _search(
        self, limit: Optional[int], collect: bool
    ) -> Tuple[int, bool, List[List[int]]]:
        """Walks the search tree with an explicit stack of empty-cell frames.

        ``limit`` caps the number of solutions recorded (``None`` = all).
        Returns ``(found, capped, solutions)``: ``capped`` is true when the
        search stopped because it reached ``limit``, and ``solutions`` holds
        the recorded boards in discovery order when ``collect`` is true.
        """
        row_used = [[False] * 10 for _ in range(GRID)]
        col_used = [[False] * 10 for _ in range(GRID)]
        box_used = [[False] * 10 for _ in range(BOX_COUNT)]
        cells: List[Tuple[int, int, int]] = []
        for index in range(CELL_COUNT):
            value = self.given[index]
            row, col = divmod(index, GRID)
            if value != 0:
                box = box_index(row, col)
                row_used[row][value] = True
                col_used[col][value] = True
                box_used[box][value] = True
            else:
                cells.append((row, col, box_index(row, col)))

        count_cells = len(cells)
        solutions: List[List[int]] = []
        found = 0
        capped = False

        if count_cells == 0:
            # A completed, conflict-free board is its own single solution.
            found = 1
            if collect:
                solutions.append(list(self.given))
            if limit is not None and found >= limit:
                capped = True
        else:
            next_digit = [1] * count_cells
            placed = [0] * count_cells
            cell = 0

            while cell >= 0:
                if next_digit[cell] > 9:
                    # This cell is exhausted: step back to the previous cell.
                    next_digit[cell] = 1
                    if cell == 0:
                        cell = -1
                    else:
                        self.backtracks += 1
                        cell -= 1
                        row, col, box = cells[cell]
                        digit = placed[cell]
                        row_used[row][digit] = False
                        col_used[col][digit] = False
                        box_used[box][digit] = False
                        placed[cell] = 0
                    continue

                digit = next_digit[cell]
                next_digit[cell] = digit + 1
                row, col, box = cells[cell]

                self.nodes_visited += 1
                self.constraint_checks += 1
                if row_used[row][digit]:
                    continue
                self.constraint_checks += 1
                if col_used[col][digit]:
                    continue
                self.constraint_checks += 1
                if box_used[box][digit]:
                    continue

                placed[cell] = digit
                row_used[row][digit] = True
                col_used[col][digit] = True
                box_used[box][digit] = True
                self.placements += 1

                if cell == count_cells - 1:
                    found += 1
                    if collect:
                        board = list(self.given)
                        for index in range(count_cells):
                            other_row, other_col, _ = cells[index]
                            board[other_row * GRID + other_col] = placed[index]
                        solutions.append(board)
                    if limit is not None and found >= limit:
                        capped = True
                        break
                    # Undo the last digit and keep looking in the same cell.
                    row_used[row][digit] = False
                    col_used[col][digit] = False
                    box_used[box][digit] = False
                    placed[cell] = 0
                else:
                    cell += 1
                    next_digit[cell] = 1

        self.solutions_found += found
        return found, capped, solutions
