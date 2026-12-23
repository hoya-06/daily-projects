"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. The last row, ``entries``, is the heap array in index order
  as ``[k1=v1, k2=v2]``.
* **JSON**: a pretty-printed object with the same numbers; ``entries`` is a
  one-line array of ``{"key": ..., "value": ...}`` objects in array order.
  Non-ASCII text stays readable; only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List, Tuple

from .engine import RunResult, format_entries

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


def _render_entries_json(entries: List[Tuple[str, str]]) -> str:
    parts = [
        f'{{"key": {json_quote(key)}, "value": {json_quote(value)}}}'
        for key, value in entries
    ]
    return "[" + ", ".join(parts) + "]"


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows = [
        ("variant", result.variant),
        ("size", str(result.size)),
        ("peakSize", str(result.peak_size)),
        ("capacity", str(result.capacity)),
        ("operations", str(result.operations)),
        ("pushes", str(result.pushes)),
        ("pops", str(result.pops)),
        ("deletes", str(result.deletes)),
        ("builds", str(result.builds)),
        ("sorts", str(result.sorts)),
        ("comparisons", str(result.comparisons)),
        ("swaps", str(result.swaps)),
        ("siftUps", str(result.sift_ups)),
        ("siftDowns", str(result.sift_downs)),
        ("reallocations", str(result.reallocations)),
        ("entries", format_entries(result.entries)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "variant": {json_quote(result.variant)},')
    lines.append(f'  "size": {result.size},')
    lines.append(f'  "peakSize": {result.peak_size},')
    lines.append(f'  "capacity": {result.capacity},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "pushes": {result.pushes},')
    lines.append(f'  "pops": {result.pops},')
    lines.append(f'  "deletes": {result.deletes},')
    lines.append(f'  "builds": {result.builds},')
    lines.append(f'  "sorts": {result.sorts},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "swaps": {result.swaps},')
    lines.append(f'  "siftUps": {result.sift_ups},')
    lines.append(f'  "siftDowns": {result.sift_downs},')
    lines.append(f'  "reallocations": {result.reallocations},')
    lines.append(f'  "entries": {_render_entries_json(result.entries)}')
    lines.append("}")
    return "\n".join(lines) + "\n"
