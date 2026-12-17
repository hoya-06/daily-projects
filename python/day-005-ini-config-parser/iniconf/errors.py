"""The failures a run can report.

The exit status tells the kinds apart. A :class:`UsageError` comes from the
command line and exits with status 2; so does a well-formed ``--get`` query
that the configuration does not answer (:class:`QueryLookupError`).
An :class:`InputError` comes from a file itself — unreadable, not UTF-8, or
not following the INI rules of the day — and exits with status 3.
"""

from __future__ import annotations


class UsageError(Exception):
    """The command line cannot be understood."""


class QuerySyntaxError(UsageError):
    """The value of ``--get`` does not follow the query grammar."""


class QueryLookupError(Exception):
    """A well-formed query names no value in the merged configuration."""


class InputError(Exception):
    """The input cannot be read, or does not follow the rules of the day."""


class IniError(InputError):
    """A file that breaks the INI grammar."""


def at(source: str, line: int, column: int, message: str) -> IniError:
    """Builds an error naming the file and the position where parsing stopped.

    ``line`` counts line terminators from 1 and ``column`` counts Unicode code
    points from the start of that line, so the position is the one a text
    editor would show. The line ends at ``\\r\\n``, bare ``\\r`` or ``\\n``.
    """
    return IniError(f"{source}: line {line}, column {column}: {message}")
