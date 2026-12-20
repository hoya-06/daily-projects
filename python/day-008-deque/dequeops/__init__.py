"""Day 008 — double-ended queue with two interchangeable backends.

Public API re-exports so tests and callers can import from the package.
"""

from .backends import ArrayDeque, LinkedDeque, make_deque
from .engine import RunResult, execute, format_contents
from .errors import DequeError, InputError, ScriptError, UsageError
from .report import json_quote, render_json, render_stats
from .script import (
    MAX_INDEX,
    Op,
    Source,
    decode_utf8,
    parse_index,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)

__all__ = [
    "ArrayDeque",
    "DequeError",
    "InputError",
    "LinkedDeque",
    "MAX_INDEX",
    "Op",
    "RunResult",
    "ScriptError",
    "Source",
    "UsageError",
    "decode_utf8",
    "execute",
    "format_contents",
    "json_quote",
    "make_deque",
    "parse_index",
    "parse_line",
    "parse_script",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
