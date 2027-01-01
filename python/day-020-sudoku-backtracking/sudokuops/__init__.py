"""Day 020 — Sudoku backtracking solver (Python).

A small package that reads an operation script, parses it strictly and runs
it against a standard 9 x 9 Sudoku solver built entirely from scratch: an
iterative backtracking search with an explicit stack (no recursion), plain
boolean tables for rows, columns and 3 x 3 boxes, givens (`set` / `unset` /
`puzzle`), candidates, first solution, solution counting with a cap, and
deterministic counters.

Run with ``python3 -m sudokuops [--stats | --json] [FILE]``.
"""

from .engine import RunResult, execute
from .errors import InputError, ScriptError, SolverError, UsageError
from .solver import (
    DEFAULT_COUNT_LIMIT,
    GRID,
    MAX_COUNT_LIMIT,
    Sudoku,
)

__all__ = [
    "DEFAULT_COUNT_LIMIT",
    "GRID",
    "InputError",
    "MAX_COUNT_LIMIT",
    "RunResult",
    "ScriptError",
    "SolverError",
    "Sudoku",
    "UsageError",
    "execute",
]
