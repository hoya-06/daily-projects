"""Rendering the three output forms byte for byte.

The layouts are written down here rather than left to a formatting library,
so the Java and C versions reproduce them exactly:

* **diff**: nothing at all when the files are identical; otherwise the
  ``---``/``+++`` header, then each hunk's ``@@ ... @@`` line and its lines
  prefixed with ``' '``, ``'-'`` or ``'+'``. A line that had no terminator is
  followed by ``\\ No newline at end of file``. Output lines always end in LF.
* **stats**: ``key  value`` rows padded to 12 columns, then one indented row
  per hunk.
* **JSON**: a pretty-printed object with the paths, counts and a list of hunk
  objects. Non-ASCII text stays readable; only JSON's mandatory escapes are
  used.
"""

from __future__ import annotations

from typing import List

from .diffgen import DiffSummary
from .lcs import Op

#: Printed after a line that has no terminator.
NO_NEWLINE_MARKER = "\\ No newline at end of file"


def json_quote(text: str) -> str:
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


def render_diff(summary: DiffSummary, ops: List[Op]) -> str:
    """Renders the unified diff; empty when the files are identical."""
    if not summary.hunks:
        return ""

    parts: List[str] = [
        f"--- {summary.old_name}\n",
        f"+++ {summary.new_name}\n",
    ]
    for hunk in summary.hunks:
        parts.append(hunk.header() + "\n")
        for index in range(hunk.range_start, hunk.range_end):
            op = ops[index]
            parts.append(op.kind + op.line.text + "\n")
            if not op.line.newline:
                parts.append(NO_NEWLINE_MARKER + "\n")
    return "".join(parts)


def render_stats(summary: DiffSummary) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows = [
        ("old", summary.old_name),
        ("new", summary.new_name),
        ("identical", "yes" if summary.identical else "no"),
        ("context", str(summary.context)),
        ("oldLines", str(summary.old_lines)),
        ("newLines", str(summary.new_lines)),
        ("added", str(summary.added)),
        ("removed", str(summary.removed)),
        ("unchanged", str(summary.unchanged)),
        ("hunks", str(len(summary.hunks))),
    ]
    lines = [f"{key:<12}  {value}\n" for key, value in rows]
    for number, hunk in enumerate(summary.hunks, start=1):
        lines.append(
            f"  hunk {number}  {hunk.header()}  "
            f"added {hunk.added} removed {hunk.removed}\n"
        )
    return "".join(lines)


def render_json(summary: DiffSummary) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "old": {json_quote(summary.old_name)},')
    lines.append(f'  "new": {json_quote(summary.new_name)},')
    lines.append(
        f'  "identical": {"true" if summary.identical else "false"},'
    )
    lines.append(f'  "context": {summary.context},')
    lines.append(f'  "oldLines": {summary.old_lines},')
    lines.append(f'  "newLines": {summary.new_lines},')
    lines.append(f'  "added": {summary.added},')
    lines.append(f'  "removed": {summary.removed},')
    lines.append(f'  "unchanged": {summary.unchanged},')
    lines.append(f'  "hunkCount": {len(summary.hunks)},')
    if not summary.hunks:
        lines.append('  "hunks": []')
    else:
        lines.append('  "hunks": [')
        for index, hunk in enumerate(summary.hunks):
            lines.append("    {")
            lines.append(f'      "oldStart": {hunk.old_start},')
            lines.append(f'      "oldCount": {hunk.old_count},')
            lines.append(f'      "newStart": {hunk.new_start},')
            lines.append(f'      "newCount": {hunk.new_count},')
            lines.append(f'      "added": {hunk.added},')
            lines.append(f'      "removed": {hunk.removed}')
            lines.append("    }" + ("," if index + 1 < len(summary.hunks) else ""))
        lines.append("  ]")
    lines.append("}")
    return "\n".join(lines) + "\n"
