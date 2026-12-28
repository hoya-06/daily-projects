"""Day 016 — 0/1 knapsack dynamic programming solver.

Public API re-exports so tests and callers can import from the package.
"""

from .engine import RunResult, execute
from .errors import InputError, KnapError, ScriptError, UsageError
from .knapsack import (
    MAX_CAPACITY,
    MAX_CELLS,
    MAX_TABLE_CELLS,
    MAX_VALUE,
    Item,
    Knapsack,
    format_item,
    format_names,
)
from .report import KEY_WIDTH, json_quote, render_json, render_stats
from .script import (
    ARITY,
    Op,
    Source,
    decode_utf8,
    parse_capacity,
    parse_line,
    parse_non_negative,
    parse_script,
    parse_value,
    parse_weight,
    read_script,
    split_lines,
)

__all__ = [
    "ARITY",
    "InputError",
    "Item",
    "KEY_WIDTH",
    "KnapError",
    "Knapsack",
    "MAX_CAPACITY",
    "MAX_CELLS",
    "MAX_TABLE_CELLS",
    "MAX_VALUE",
    "Op",
    "RunResult",
    "ScriptError",
    "Source",
    "UsageError",
    "decode_utf8",
    "execute",
    "format_item",
    "format_names",
    "json_quote",
    "parse_capacity",
    "parse_line",
    "parse_non_negative",
    "parse_script",
    "parse_value",
    "parse_weight",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
