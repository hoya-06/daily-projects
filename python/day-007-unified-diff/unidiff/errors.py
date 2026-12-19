"""The failures a run can report.

Two kinds, told apart by where they come from and by the exit status:

* :class:`UsageError` — the command line cannot be understood (exit status 2);
* :class:`InputError` — an input cannot be read, is not valid UTF-8, or is too
  large to compare (exit status 3).

A run that finds differences is not an error: it exits with status 1 after
printing its report.
"""

from __future__ import annotations


class UsageError(Exception):
    """The command line cannot be understood."""


class InputError(Exception):
    """The input cannot be read, is not valid UTF-8, or is too large."""
