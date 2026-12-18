"""The failures a run can report.

Three kinds, told apart by where they come from and by the exit status:

* :class:`UsageError` — the command line cannot be understood (exit status 2);
* :class:`InputError` — the input cannot be read, or is not valid UTF-8
  (exit status 3);
* :class:`ExpressionError` — the program breaks the expression grammar or
  fails while it is evaluated; it carries the source position where it
  happened, counted in line and Unicode code point (exit status 3).
"""

from __future__ import annotations


class UsageError(Exception):
    """The command line cannot be understood."""


class InputError(Exception):
    """The input cannot be read, or is not valid UTF-8."""


class ExpressionError(Exception):
    """A syntax or evaluation error at a position in the expression source."""

    def __init__(self, line: int, column: int, message: str) -> None:
        super().__init__(message)
        self.line = line
        self.column = column
        self.message = message

    def describe(self, source: str) -> str:
        """The complete message, naming the source and the position."""
        return f"{source}: line {self.line}, column {self.column}: {self.message}"
