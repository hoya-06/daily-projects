"""CSV parsing and column profiling — Day 003.

The public surface is small on purpose: parse a document into a
:class:`~csvagg.parser.Table`, profile its columns into a
:class:`~csvagg.profile.TableProfile`, and render that profile as text or JSON.
"""

from __future__ import annotations

from .errors import CsvError, InputError, UsageError
from .numbers import (
    MAX_MAGNITUDE,
    SCALE,
    format_hundredths,
    format_value,
    parse_decimal,
    parse_integer,
)
from .parser import Table, parse_csv
from .profile import ColumnProfile, TableProfile, profile_table
from .reader import read_text
from .report import render_json, render_text

__all__ = [
    "CsvError",
    "ColumnProfile",
    "InputError",
    "MAX_MAGNITUDE",
    "SCALE",
    "Table",
    "TableProfile",
    "UsageError",
    "format_hundredths",
    "format_value",
    "parse_csv",
    "parse_decimal",
    "parse_integer",
    "profile_table",
    "read_text",
    "render_json",
    "render_text",
]
