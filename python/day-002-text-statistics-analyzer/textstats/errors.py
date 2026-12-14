"""Exceptions that carry a message meant for a human.

The two kinds are kept apart because they lead to different exit statuses:
a bad command line is the caller's mistake (:class:`UsageError`, status 2),
while an unreadable or malformed input is about the data
(:class:`InputError`, status 3).
"""

from __future__ import annotations


class TextStatsError(Exception):
    """Base class for every error this package reports to the user."""


class UsageError(TextStatsError):
    """The command line could not be understood."""


class InputError(TextStatsError):
    """The input could not be read, or was not valid UTF-8."""
