"""The failures a run can report.

The exit status tells the kinds apart: a :class:`UsageError` or a path lookup
failure comes from the command line and exits with status 2, while an
:class:`InputError` comes from the document itself — unreadable, not UTF-8, or
not JSON — and exits with status 3.
"""

from __future__ import annotations


class UsageError(Exception):
    """The command line cannot be understood."""


class PathSyntaxError(UsageError):
    """The value of ``--path`` does not follow the path grammar."""


class PathLookupError(Exception):
    """A well-formed path does not lead to a value in the document."""


class InputError(Exception):
    """The input cannot be read, or does not follow the rules of the day."""


class JsonError(InputError):
    """A document that breaks the JSON grammar."""


def at(line: int, column: int, message: str) -> JsonError:
    """Builds an error that names the position where parsing stopped.

    ``line`` counts line terminators from 1 and ``column`` counts Unicode code
    points from the start of that line, so the position is the one a text
    editor would show. The line ends at ``\\r\\n``, bare ``\\r`` or ``\\n``.
    """
    return JsonError(f"line {line}, column {column}: {message}")
