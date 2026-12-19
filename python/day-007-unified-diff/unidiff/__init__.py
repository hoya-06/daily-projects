"""Day 007 — LCS-based unified diff generator.

Public API re-exports so tests and callers can import from the package.
"""

from .diffgen import DiffSummary, Hunk, build_summary
from .errors import InputError, UsageError
from .lcs import DELETE, EQUAL, INSERT, MAX_DP_CELLS, Op, build_script, lcs_length
from .reader import Line, TextFile, decode_utf8, read_text_file, split_lines
from .report import render_diff, render_json, render_stats

__all__ = [
    "DELETE",
    "DiffSummary",
    "EQUAL",
    "Hunk",
    "INSERT",
    "InputError",
    "Line",
    "MAX_DP_CELLS",
    "Op",
    "TextFile",
    "UsageError",
    "build_script",
    "build_summary",
    "decode_utf8",
    "lcs_length",
    "read_text_file",
    "render_diff",
    "render_json",
    "render_stats",
    "split_lines",
]
