"""Strict INI reading, layered overrides and summaries — Day 005.

The public surface is small on purpose: parse one file into a document
(:func:`~iniconf.parser.parse_document`), merge the documents into one
configuration (:func:`~iniconf.config.merge`), summarize it
(:func:`~iniconf.summary.summarize`), select one value with a query
(:func:`~iniconf.query.resolve`), and render the result as text or JSON.
"""

from __future__ import annotations

from .cli import main
from .config import Config, Key, Section, merge, type_counts
from .errors import (
    IniError,
    InputError,
    QueryLookupError,
    QuerySyntaxError,
    UsageError,
)
from .parser import Assignment, Document, parse_document, split_lines
from .query import check_query, resolve, split_query
from .reader import decode_utf8, read_text
from .report import json_quote, render_json, render_text, render_value
from .summary import ELLIPSIS, PREVIEW_LIMIT, Summary, key_path, preview, summarize
from .values import DECIMAL, INTEGER, KINDS, STRING, BOOLEAN, Value, infer, string

__all__ = [
    "Assignment",
    "BOOLEAN",
    "Config",
    "DECIMAL",
    "Document",
    "ELLIPSIS",
    "INTEGER",
    "IniError",
    "InputError",
    "KINDS",
    "Key",
    "PREVIEW_LIMIT",
    "QueryLookupError",
    "QuerySyntaxError",
    "STRING",
    "Section",
    "Summary",
    "UsageError",
    "Value",
    "check_query",
    "decode_utf8",
    "infer",
    "json_quote",
    "key_path",
    "main",
    "merge",
    "parse_document",
    "preview",
    "read_text",
    "render_json",
    "render_text",
    "render_value",
    "resolve",
    "split_lines",
    "split_query",
    "string",
    "summarize",
    "type_counts",
]
