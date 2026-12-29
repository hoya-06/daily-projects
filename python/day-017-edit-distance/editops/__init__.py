"""Day 017 — Levenshtein edit distance and sequence alignment DP solver.

Public API re-exports so tests and callers can import from the package.
"""

from .editdistance import (
    DELETE,
    INSERT,
    KEEP,
    MAX_CELLS,
    MAX_COST,
    MAX_TABLE_CELLS,
    REPLACE,
    SYMBOLS,
    EditDistance,
    Step,
    format_row,
)
from .engine import RunResult, execute
from .errors import EditError, InputError, ScriptError, UsageError
from .report import KEY_WIDTH, json_quote, render_json, render_stats
from .script import (
    ARITY,
    Op,
    Source,
    decode_utf8,
    parse_cost,
    parse_line,
    parse_non_negative,
    parse_script,
    read_script,
    split_lines,
)

__all__ = [
    "ARITY",
    "DELETE",
    "EditDistance",
    "EditError",
    "INSERT",
    "InputError",
    "KEY_WIDTH",
    "KEEP",
    "MAX_CELLS",
    "MAX_COST",
    "MAX_TABLE_CELLS",
    "Op",
    "REPLACE",
    "RunResult",
    "SYMBOLS",
    "ScriptError",
    "Source",
    "Step",
    "UsageError",
    "decode_utf8",
    "execute",
    "format_row",
    "json_quote",
    "parse_cost",
    "parse_line",
    "parse_non_negative",
    "parse_script",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
