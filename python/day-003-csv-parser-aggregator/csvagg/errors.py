"""The failures a run can report.

There are two kinds, and the exit status tells them apart: a :class:`UsageError`
comes from the command line and exits with status 2, while an
:class:`InputError` comes from the document itself — unreadable, not UTF-8, or
not CSV — and exits with status 3.
"""

from __future__ import annotations


class UsageError(Exception):
    """The command line cannot be understood."""


class InputError(Exception):
    """The input cannot be read, or does not follow the rules of the day."""


class CsvError(InputError):
    """A document that breaks the CSV grammar or the header rules."""


def at(line: int, column: int, message: str) -> CsvError:
    """Builds an error that names the position where parsing stopped.

    ``line`` counts record terminators from 1 and ``column`` counts Unicode
    code points from the start of that line, so the position is the one a text
    editor or ``awk`` would show — not a byte offset.
    """
    return CsvError(f"line {line}, column {column}: {message}")
