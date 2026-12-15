"""The two reports: a table for people, JSON for programs.

Both are pure functions of a :class:`~csvagg.profile.TableProfile`, laid out by
rules written down here rather than by a formatting library, so the Java and C
versions can reproduce them byte for byte:

* the summary block pads its labels to ten characters and puts one space after;
* the table is joined by two spaces, the name and type columns are padded on
  the right, and every number is padded on the left;
* widths are measured in Unicode code points, not in bytes;
* JSON is written with one object per line, keys in a fixed order, and
  non-ASCII text left readable.
"""

from __future__ import annotations

from typing import List

from .profile import ColumnProfile, TableProfile

#: Width the summary block pads its labels to.
SUMMARY_LABEL_WIDTH = 10

#: Two spaces between table columns.
COLUMN_GAP = "  "

#: How a delimiter that has no visible character is printed.
DELIMITER_LABELS = {"\t": "\\t", " ": "space"}


def describe_delimiter(delimiter: str) -> str:
    """The delimiter as it should be printed: a tab shows as ``\\t``."""
    return DELIMITER_LABELS.get(delimiter, delimiter)


def render_text(profile: TableProfile) -> str:
    """Renders the human-readable report, ending with a newline."""
    lines: List[str] = [
        _summary_line("input", profile.source),
        _summary_line("delimiter", describe_delimiter(profile.delimiter)),
        _summary_line("rows", str(profile.rows)),
        _summary_line("columns", str(len(profile.columns))),
        "",
    ]

    rows = [_table_header(profile)]
    rows.extend(
        _table_row(column, profile.include_stats) for column in profile.columns
    )

    widths = [
        max(_width(row[index]) for row in rows) for index in range(len(rows[0]))
    ]
    right_aligned = _right_aligned_columns(profile.include_stats)
    for row in rows:
        cells = []
        for index, cell in enumerate(row):
            padding = widths[index] - _width(cell)
            cells.append(
                " " * padding + cell if index in right_aligned else cell + " " * padding
            )
        lines.append(COLUMN_GAP.join(cells).rstrip())

    return "\n".join(lines) + "\n"


def render_json(profile: TableProfile) -> str:
    """Renders the same profile as JSON, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "input": {json_string(profile.source)},')
    lines.append(f'  "delimiter": {json_string(profile.delimiter)},')
    lines.append(f'  "rows": {profile.rows},')
    lines.append(f'  "columns": {len(profile.columns)},')
    lines.append(f'  "stats": {"true" if profile.include_stats else "false"},')
    lines.append('  "columnProfiles": [')

    for index, column in enumerate(profile.columns):
        comma = "," if index + 1 < len(profile.columns) else ""
        lines.append(f"    {_json_column(column, profile.include_stats)}{comma}")

    lines.append("  ]")
    lines.append("}")
    return "\n".join(lines) + "\n"


def json_string(text: str) -> str:
    """Quotes ``text`` as a JSON string, keeping non-ASCII text readable."""
    out = ['"']
    for char in text:
        if char == '"':
            out.append('\\"')
        elif char == "\\":
            out.append("\\\\")
        elif char == "\n":
            out.append("\\n")
        elif char == "\r":
            out.append("\\r")
        elif char == "\t":
            out.append("\\t")
        elif char == "\b":
            out.append("\\b")
        elif char == "\f":
            out.append("\\f")
        elif ord(char) < 0x20:
            out.append(f"\\u{ord(char):04x}")
        else:
            out.append(char)
    out.append('"')
    return "".join(out)


def _summary_line(label: str, value: str) -> str:
    return f"{label:<{SUMMARY_LABEL_WIDTH}} {value}"


def _table_header(profile: TableProfile) -> List[str]:
    header = ["column", "type", "count", "empty", "distinct"]
    if profile.include_stats:
        header.extend(["min", "max", "sum", "mean"])
    return header


def _table_row(column: ColumnProfile, include_stats: bool) -> List[str]:
    cells = [
        column.name,
        column.kind,
        str(column.count),
        str(column.empty),
        str(column.distinct),
    ]
    if include_stats:
        if column.is_numeric:
            cells.extend(
                [
                    column.render_minimum(),
                    column.render_maximum(),
                    column.render_total(),
                    column.render_mean(),
                ]
            )
        else:
            cells.extend(["-", "-", "-", "-"])
    return cells


def _right_aligned_columns(include_stats: bool) -> frozenset:
    """The table's numeric columns, which are padded on the left."""
    if include_stats:
        return frozenset({2, 3, 4, 5, 6, 7, 8})
    return frozenset({2, 3, 4})


def _width(text: str) -> int:
    """Width in code points, which is what a terminal column costs here."""
    return len(text)


def _json_column(column: ColumnProfile, include_stats: bool) -> str:
    parts = [
        f'"name": {json_string(column.name)}',
        f'"type": {json_string(column.kind)}',
        f'"count": {column.count}',
        f'"empty": {column.empty}',
        f'"distinct": {column.distinct}',
    ]
    if include_stats and column.is_numeric:
        parts.extend(
            [
                f'"min": {column.render_minimum()}',
                f'"max": {column.render_maximum()}',
                f'"sum": {column.render_total()}',
                f'"mean": {column.render_mean()}',
            ]
        )
    return "{" + ", ".join(parts) + "}"

