"""Day 019 — N-Queens backtracking solver (Python).

A small package that reads an operation script, parses it strictly and runs
it against an N-Queens solver built entirely from scratch: an iterative
backtracking search with an explicit stack (no recursion), plain boolean
arrays for columns and both diagonals, fixed (pre-placed) queens, first
solution, count-all and capped solution listing.

Run with ``python3 -m nqueensops [--stats | --json] [FILE]``.
"""

from .engine import RunResult, execute
from .errors import InputError, ScriptError, SolverError, UsageError
from .solver import COUNT_LIMIT, DEFAULT_LIST_LIMIT, DEFAULT_SIZE, MAX_SIZE, NQueens

__all__ = [
    "COUNT_LIMIT",
    "DEFAULT_LIST_LIMIT",
    "DEFAULT_SIZE",
    "InputError",
    "MAX_SIZE",
    "NQueens",
    "RunResult",
    "ScriptError",
    "SolverError",
    "UsageError",
    "execute",
]
