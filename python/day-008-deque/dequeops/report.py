"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 14 columns followed
  by two spaces. The inapplicable slots of a backend print ``-``: an array
  backend has no ``nodes`` count and a linked-list backend has no
  ``capacity``.
* **JSON**: a pretty-printed object with the same numbers. ``capacity`` and
  ``nodes`` are ``null`` for the backend that does not have them, ``limit``
  is ``null`` when there is no capacity limit, and an empty ``contents``
  array stays on one line. Non-ASCII text stays readable; only JSON's
  mandatory escapes are used.
"""

from __future__ import annotations

from typing import List

from .engine import RunResult

#: Width of the key column in the stats report.
KEY_WIDTH = 14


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


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows = [
        ("backend", result.backend),
        ("capacity", "-" if result.capacity is None else str(result.capacity)),
        ("limit", "none" if result.limit is None else str(result.limit)),
        ("size", str(result.size)),
        ("peakSize", str(result.peak_size)),
        ("operations", str(result.operations)),
        ("pushes", str(result.pushes)),
        ("pops", str(result.pops)),
        ("reallocations", str(result.reallocations)),
        ("nodes", "-" if result.nodes is None else str(result.nodes)),
        ("contents", "[" + ", ".join(result.contents) + "]"),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "backend": {json_quote(result.backend)},')
    lines.append(
        '  "capacity": '
        + ("null" if result.capacity is None else str(result.capacity))
        + ","
    )
    lines.append(
        '  "limit": ' + ("null" if result.limit is None else str(result.limit)) + ","
    )
    lines.append(f'  "size": {result.size},')
    lines.append(f'  "peakSize": {result.peak_size},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "pushes": {result.pushes},')
    lines.append(f'  "pops": {result.pops},')
    lines.append(f'  "reallocations": {result.reallocations},')
    lines.append(
        '  "nodes": ' + ("null" if result.nodes is None else str(result.nodes)) + ","
    )
    if not result.contents:
        lines.append('  "contents": []')
    else:
        lines.append('  "contents": [')
        for index, value in enumerate(result.contents):
            comma = "," if index + 1 < len(result.contents) else ""
            lines.append(f"    {json_quote(value)}{comma}")
        lines.append("  ]")
    lines.append("}")
    return "\n".join(lines) + "\n"
