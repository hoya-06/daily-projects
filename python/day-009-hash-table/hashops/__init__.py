"""Day 009 — hash table from scratch with two interchangeable strategies.

Public API re-exports so tests and callers can import from the package.
"""

from .engine import (
    RunResult,
    execute,
    format_entries,
    format_keys,
    format_load_factor,
)
from .errors import InputError, ScriptError, TableError, UsageError
from .hashing import FNV_OFFSET_BASIS, FNV_PRIME, fnv1a_64, format_hash
from .report import json_quote, render_json, render_stats
from .script import (
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)
from .tables import (
    INITIAL_CAPACITY,
    MAX_CAPACITY,
    MIN_CAPACITY,
    ChainingTable,
    ProbingTable,
    make_table,
)

__all__ = [
    "ChainingTable",
    "FNV_OFFSET_BASIS",
    "FNV_PRIME",
    "INITIAL_CAPACITY",
    "InputError",
    "MAX_CAPACITY",
    "MIN_CAPACITY",
    "Op",
    "ProbingTable",
    "RunResult",
    "ScriptError",
    "Source",
    "TableError",
    "UsageError",
    "decode_utf8",
    "execute",
    "fnv1a_64",
    "format_entries",
    "format_hash",
    "format_keys",
    "format_load_factor",
    "json_quote",
    "make_table",
    "parse_line",
    "parse_script",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
