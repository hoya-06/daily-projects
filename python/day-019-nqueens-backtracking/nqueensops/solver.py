"""The N-Queens solver: board state, iterative backtracking, counters.

The search is a **hand-written iterative backtracking** walk over an explicit
stack (one slot per row), so no recursion depth is ever used:

* the board is ``N x N`` with ``1 <= N <= 16`` (default ``8``), rows and
  columns indexed ``0..N-1``;
* a row either holds a *fixed* queen (``place ROW COL``) or is free; fixed
  queens never share a row, column or diagonal (``place`` rejects a
  conflicting position);
* constraints are three plain boolean arrays — ``col_used[col]``,
  ``diag_sum[row + col]`` and ``diag_diff[row - col + N - 1]`` — checked in
  that order, stopping at the first conflict;
* for each row ``0..N-1`` the search tries candidate columns in strictly
  ascending order: ``0..N-1`` for a free row, and the single fixed column for
  a row that holds a fixed queen. Because the walk is depth-first in that
  order, the first solution found is the lexicographically smallest column
  vector ``[c0, c1, ..., cN-1]``.

Deterministic counters (identical in Python, Java and C):

``nodesVisited``
    one per candidate placement examined — every ``(row, col)`` trial, whether
    it was rejected or accepted.
``placements``
    one per candidate that passed all three constraint checks and was placed.
``backtracks``
    one per time a row ran out of candidates and the search stepped back to
    the previous row (the root row is not counted, and the undo performed
    right after recording a solution is not a step back).
``constraintChecks``
    one per boolean-array lookup: the column check is always counted, the
    diagonal-sum check is counted only when the column was free, and the
    diagonal-difference check only when both earlier checks passed.
``solutionsFound``
    one per complete solution reached (``solve`` stops at the first one,
    ``list`` stops at its limit, ``count`` explores the whole tree).
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import SolverError

#: Board size used before the first ``size`` command and after ``clear``.
DEFAULT_SIZE = 8

#: Largest board size accepted by ``size``.
MAX_SIZE = 16

#: ``count`` is refused above this size (the exhaustive search is too slow).
COUNT_LIMIT = 13

#: Number of solutions ``list`` prints when no LIMIT is given.
DEFAULT_LIST_LIMIT = 10

#: Largest LIMIT accepted by ``list``.
MAX_LIST_LIMIT = 1000


def format_solution(solution: List[int]) -> str:
    """Formats a column vector as ``[c0, c1, ..., cN-1]``."""
    return "[" + ", ".join(str(column) for column in solution) + "]"


def format_board(solution: List[int]) -> List[str]:
    """Renders a solution board as ``N`` lines of ``Q`` and ``.`` cells."""
    size = len(solution)
    lines: List[str] = []
    for row in range(size):
        cells = ["Q" if solution[row] == column else "." for column in range(size)]
        lines.append(" ".join(cells))
    return lines


class NQueens:
    """Board state, fixed queens, cumulative counters and the search."""

    def __init__(self) -> None:
        self.size = DEFAULT_SIZE
        self.fixed: List[int] = [-1] * DEFAULT_SIZE

        # Cumulative counters (kept across size / place / remove / clear).
        self.solves = 0
        self.counts = 0
        self.lists = 0
        self.nodes_visited = 0
        self.placements = 0
        self.backtracks = 0
        self.constraint_checks = 0
        self.solutions_found = 0

        # Last solution printed by `solve`, or None.
        self.last_solution: Optional[List[int]] = None

    # -- board configuration ------------------------------------------------

    @property
    def fixed_count(self) -> int:
        """Number of currently fixed queens."""
        return sum(1 for column in self.fixed if column >= 0)

    def set_size(self, size: int) -> None:
        """``size N``: resets the board, drops fixed queens and last result."""
        self.size = size
        self.fixed = [-1] * size
        self.last_solution = None

    def place(self, row: int, column: int) -> None:
        """``place ROW COL``: fixes a queen at (ROW, COL)."""
        size = self.size
        if row >= size or column >= size:
            raise SolverError(
                f"position ({row}, {column}) is outside the {size} x {size} board."
            )
        if self.fixed[row] == column:
            raise SolverError(f"a queen is already fixed at ({row}, {column}).")
        for other_row in range(size):
            other_column = self.fixed[other_row]
            if other_column < 0:
                continue
            if (
                other_row == row
                or other_column == column
                or other_row - other_column == row - column
                or other_row + other_column == row + column
            ):
                raise SolverError(
                    f"queen at ({row}, {column}) conflicts with fixed queen "
                    f"at ({other_row}, {other_column})."
                )
        self.fixed[row] = column
        self.last_solution = None

    def remove(self, row: int, column: int) -> None:
        """``remove ROW COL``: removes the fixed queen at (ROW, COL)."""
        size = self.size
        if row >= size or column >= size:
            raise SolverError(
                f"position ({row}, {column}) is outside the {size} x {size} board."
            )
        if self.fixed[row] != column:
            raise SolverError(f"no fixed queen at ({row}, {column}).")
        self.fixed[row] = -1
        self.last_solution = None

    def clear(self) -> None:
        """``clear``: back to the default board; keeps the counters."""
        self.size = DEFAULT_SIZE
        self.fixed = [-1] * DEFAULT_SIZE
        self.last_solution = None

    # -- queries ------------------------------------------------------------

    def dump_lines(self) -> List[str]:
        """``dump``: read-only view of the size, fixed queens and board."""
        lines = [f"size: {self.size}"]
        entries = [
            f"({row}, {self.fixed[row]})"
            for row in range(self.size)
            if self.fixed[row] >= 0
        ]
        lines.append("fixed: [" + ", ".join(entries) + "]")
        lines.append("board:")
        for row in range(self.size):
            cells = [
                "Q" if self.fixed[row] == column else "."
                for column in range(self.size)
            ]
            lines.append(" ".join(cells))
        return lines

    # -- solving ------------------------------------------------------------

    def solve(self) -> List[str]:
        """``solve``: prints the lexicographically first solution, or none."""
        _, solutions = self._search(limit=1, collect=True)
        if solutions:
            self.last_solution = solutions[0]
            lines = [format_solution(solutions[0])]
            lines.extend(format_board(solutions[0]))
        else:
            self.last_solution = None
            lines = ["no solution."]
        self.solves += 1
        return lines

    def count(self) -> List[str]:
        """``count``: counts every valid solution respecting fixed queens."""
        if self.size > COUNT_LIMIT:
            raise SolverError(
                f"board size {self.size} exceeds the count limit of {COUNT_LIMIT}."
            )
        found, _ = self._search(limit=None, collect=False)
        self.counts += 1
        return [str(found)]

    def list_solutions(self, limit: int) -> List[str]:
        """``list [LIMIT]``: lists up to LIMIT solutions lexicographically."""
        _, solutions = self._search(limit=limit, collect=True)
        self.lists += 1
        return [format_solution(solution) for solution in solutions]

    # -- the iterative backtracking search ----------------------------------

    def _search(
        self, limit: Optional[int], collect: bool
    ) -> Tuple[int, List[List[int]]]:
        """Walks the search tree with an explicit stack of row frames.

        ``limit`` caps the number of solutions recorded (``None`` = all).
        Returns ``(found, solutions)`` where the solutions are in discovery
        (lexicographic) order; when ``collect`` is false the list stays empty.
        """
        size = self.size
        fixed = self.fixed
        col_used = [False] * size
        diag_sum = [False] * (2 * size - 1)
        diag_diff = [False] * (2 * size - 1)
        placed = [-1] * size
        next_candidate = [0] * size
        solutions: List[List[int]] = []

        found = 0
        row = 0

        while row >= 0:
            candidate_count = 1 if fixed[row] >= 0 else size
            if next_candidate[row] >= candidate_count:
                # This row is exhausted: step back to the previous row.
                next_candidate[row] = 0
                if row == 0:
                    row = -1
                else:
                    self.backtracks += 1
                    row -= 1
                    column = placed[row]
                    col_used[column] = False
                    diag_sum[row + column] = False
                    diag_diff[row - column + size - 1] = False
                    placed[row] = -1
                continue

            candidate = next_candidate[row]
            next_candidate[row] = candidate + 1
            column = fixed[row] if fixed[row] >= 0 else candidate

            self.nodes_visited += 1
            self.constraint_checks += 1
            if col_used[column]:
                continue
            self.constraint_checks += 1
            if diag_sum[row + column]:
                continue
            self.constraint_checks += 1
            if diag_diff[row - column + size - 1]:
                continue

            placed[row] = column
            col_used[column] = True
            diag_sum[row + column] = True
            diag_diff[row - column + size - 1] = True
            self.placements += 1

            if row == size - 1:
                found += 1
                if collect:
                    solutions.append(list(placed))
                if limit is not None and found >= limit:
                    break
                # Undo the last queen and keep looking in the same row.
                col_used[column] = False
                diag_sum[row + column] = False
                diag_diff[row - column + size - 1] = False
                placed[row] = -1
            else:
                row += 1
                next_candidate[row] = 0

        self.solutions_found += found
        return found, solutions
