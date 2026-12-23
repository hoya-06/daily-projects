"""Day 011 — binary heap (priority queue) from scratch: min-heap and max-heap.

Public API re-exports so tests and callers can import from the package.
"""

from .engine import RunResult, execute, format_entries, format_entry
from .errors import HeapError, InputError, ScriptError, UsageError
from .heap import (
    INITIAL_CAPACITY,
    VARIANTS,
    BinaryHeap,
    Entry,
    compare_keys,
    make_heap,
)
from .report import KEY_WIDTH, json_quote, render_json, render_stats
from .script import (
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)

__all__ = [
    "BinaryHeap",
    "Entry",
    "HeapError",
    "INITIAL_CAPACITY",
    "InputError",
    "KEY_WIDTH",
    "Op",
    "RunResult",
    "ScriptError",
    "Source",
    "UsageError",
    "VARIANTS",
    "compare_keys",
    "decode_utf8",
    "execute",
    "format_entries",
    "format_entry",
    "json_quote",
    "make_heap",
    "parse_line",
    "parse_script",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
