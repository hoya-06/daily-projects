"""Day 010 — binary search tree from scratch with two variants.

Public API re-exports so tests and callers can import from the package.
"""

from .engine import RunResult, execute, format_keys
from .errors import InputError, ScriptError, TreeError, UsageError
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
from .tree import (
    TRAVERSAL_ORDERS,
    AvlTree,
    BinarySearchTree,
    Node,
    PlainTree,
    compare_keys,
    make_tree,
)

__all__ = [
    "AvlTree",
    "BinarySearchTree",
    "InputError",
    "KEY_WIDTH",
    "Node",
    "Op",
    "PlainTree",
    "RunResult",
    "ScriptError",
    "Source",
    "TRAVERSAL_ORDERS",
    "TreeError",
    "UsageError",
    "compare_keys",
    "decode_utf8",
    "execute",
    "format_keys",
    "json_quote",
    "make_tree",
    "parse_line",
    "parse_script",
    "read_script",
    "render_json",
    "render_stats",
    "split_lines",
]
