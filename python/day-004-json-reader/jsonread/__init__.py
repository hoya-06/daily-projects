"""Strict JSON reading, path queries and tree summaries — Day 004.

The public surface is small on purpose: parse a document into a value tree
(:func:`~jsonread.parser.parse_json`), summarize it
(:func:`~jsonread.summary.summarize`), select one value with a path
(:func:`~jsonread.path.lookup`), and render the result as text or JSON.
"""

from __future__ import annotations

from .errors import InputError, JsonError, PathLookupError, PathSyntaxError, UsageError
from .model import (
    ArrayNode,
    BooleanNode,
    KINDS,
    NullNode,
    NumberNode,
    ObjectNode,
    StringNode,
)
from .numbers import compare_numbers
from .parser import MAX_DEPTH, parse_json
from .path import Index, Key, lookup, parse_path
from .reader import read_text
from .report import (
    json_quote,
    render_compact,
    render_selected,
    render_summary_json,
    render_summary_text,
)
from .summary import Summary, summarize

__all__ = [
    "ArrayNode",
    "BooleanNode",
    "Index",
    "InputError",
    "JsonError",
    "KINDS",
    "Key",
    "MAX_DEPTH",
    "NullNode",
    "NumberNode",
    "ObjectNode",
    "PathLookupError",
    "PathSyntaxError",
    "StringNode",
    "Summary",
    "UsageError",
    "compare_numbers",
    "json_quote",
    "lookup",
    "parse_json",
    "parse_path",
    "read_text",
    "render_compact",
    "render_selected",
    "render_summary_json",
    "render_summary_text",
    "summarize",
]
