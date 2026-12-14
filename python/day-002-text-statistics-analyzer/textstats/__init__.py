"""Day 002 — text statistics and word frequency analysis.

Counts lines, words, characters, bytes and sentences in a UTF-8 document and
ranks its words, either from a file or from standard input.

Example
-------
    python3 -m textstats --top 5 -i samples/sample.txt
"""

from __future__ import annotations

from .analysis import Analysis, analyze
from .counters import (
    TextMetrics,
    count_lines,
    count_sentences,
    measure,
    tokenize,
)
from .errors import InputError, TextStatsError, UsageError
from .frequency import WordFrequency, count_frequencies, limit
from .reader import decode_utf8, read_bytes, read_text
from .report import json_string, render_json, render_text

__all__ = [
    "Analysis",
    "InputError",
    "TextMetrics",
    "TextStatsError",
    "UsageError",
    "WordFrequency",
    "analyze",
    "count_frequencies",
    "count_lines",
    "count_sentences",
    "decode_utf8",
    "json_string",
    "limit",
    "measure",
    "read_bytes",
    "read_text",
    "render_json",
    "render_text",
    "tokenize",
]
