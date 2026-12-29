"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastDistance`` shows ``-`` until a DP command has completed
  (and after ``clear``).
* **JSON**: a pretty-printed object with the same fields; the absent distance
  is ``null``. Non-ASCII text stays readable; only JSON's mandatory escapes
  are used.
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .engine import RunResult

#: Width of the key column in the stats report.
KEY_WIDTH = 20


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


def _number(value: Optional[int]) -> str:
    return "-" if value is None else str(value)


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("operations", str(result.operations)),
        ("runs", str(result.runs)),
        ("dpCells", str(result.dp_cells)),
        ("comparisons", str(result.comparisons)),
        ("matches", str(result.matches)),
        ("substitutions", str(result.substitutions)),
        ("deletions", str(result.deletions)),
        ("insertions", str(result.insertions)),
        ("lastDistance", _number(result.last_distance)),
        ("lenA", str(result.len_a)),
        ("lenB", str(result.len_b)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_distance = (
        "null" if result.last_distance is None else str(result.last_distance)
    )
    lines: List[str] = ["{"]
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "runs": {result.runs},')
    lines.append(f'  "dpCells": {result.dp_cells},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "matches": {result.matches},')
    lines.append(f'  "substitutions": {result.substitutions},')
    lines.append(f'  "deletions": {result.deletions},')
    lines.append(f'  "insertions": {result.insertions},')
    lines.append(f'  "lastDistance": {last_distance},')
    lines.append(f'  "lenA": {result.len_a},')
    lines.append(f'  "lenB": {result.len_b}')
    lines.append("}")
    return "\n".join(lines) + "\n"
