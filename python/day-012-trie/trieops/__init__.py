"""Day 012 — character trie (prefix tree) built from scratch over Unicode code points.

Public API re-exports so tests and callers can import from the package.
"""

from .engine import RunResult, execute, format_words
from .errors import InputError, ScriptError, TrieError, UsageError
from .report import KEY_WIDTH, json_quote, render_json, render_stats
from .script import (
    ARITY,
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)
from .trie import Node, Trie, display_char, format_code_point

__all__ = [
    "ARITY",
    "InputError",
    "KEY_WIDTH",
    "Node",
    "Op",
    "RunResult",
    "ScriptError",
    "Source",
    "Trie",
    "TrieError",
    "UsageError",
    "decode_utf8",
    "display_char",
    "execute",
    "format_code_point",
    "format_words",
    "json_quote",
    "parse_line",
    "parse_script",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
