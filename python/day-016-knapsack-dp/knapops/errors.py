"""The failures a run can report.

Four kinds, told apart by where they come from and by the exit status:

* :class:`UsageError` — the command line cannot be understood (exit status 2);
* :class:`ScriptError` — an operation script has a syntax error or an
  operation cannot be carried out (duplicate item, missing item, DP table
  too large, table output too large, value overflow); it carries the 1-based
  line and column (in code points) where it happened (exit status 2);
* :class:`InputError` — the script file cannot be read or is not valid UTF-8
  (exit status 3);
* :class:`KnapError` — raised inside the solver; the engine turns it into a
  :class:`ScriptError` at the position of the operation that failed.
"""

from __future__ import annotations


class UsageError(Exception):
    """The command line cannot be understood."""


class InputError(Exception):
    """The script cannot be read or is not valid UTF-8."""


class ScriptError(Exception):
    """A script line is malformed or an operation failed at runtime."""

    def __init__(self, line: int, column: int, message: str) -> None:
        super().__init__(message)
        self.line = line
        self.column = column
        self.message = message


class KnapError(Exception):
    """An operation cannot be carried out by the knapsack solver."""
