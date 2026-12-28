"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastCapacity``, ``lastValue`` and ``lastWeight`` show
  ``-`` until a ``solve`` or ``table`` command has completed (and after
  ``clear``); ``lastChosen`` shows ``[a, c]`` or ``-``.
* **JSON**: a pretty-printed object with the same fields; absent values are
  ``null`` and ``lastChosen`` is a one-line array of JSON strings. Non-ASCII
  text stays readable; only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List, Optional, Sequence, Tuple

from .engine import RunResult
from .knapsack import format_names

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


def _names_json(names: List[str]) -> str:
    return "[" + ", ".join(json_quote(name) for name in names) + "]"


def _names_stats(names: Optional[Sequence[str]]) -> str:
    if names is None:
        return "-"
    return format_names(names)


def _number(value: Optional[int]) -> str:
    return "-" if value is None else str(value)


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("items", str(result.items)),
        ("peakItems", str(result.peak_items)),
        ("operations", str(result.operations)),
        ("adds", str(result.adds)),
        ("removes", str(result.removes)),
        ("solves", str(result.solves)),
        ("dpCells", str(result.dp_cells)),
        ("transitions", str(result.transitions)),
        ("comparisons", str(result.comparisons)),
        ("lastCapacity", _number(result.last_capacity)),
        ("lastValue", _number(result.last_value)),
        ("lastWeight", _number(result.last_weight)),
        ("lastChosen", _names_stats(result.last_chosen)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_capacity = "null" if result.last_capacity is None else str(result.last_capacity)
    last_value = "null" if result.last_value is None else str(result.last_value)
    last_weight = "null" if result.last_weight is None else str(result.last_weight)
    chosen = (
        "null" if result.last_chosen is None else _names_json(result.last_chosen)
    )
    lines: List[str] = ["{"]
    lines.append(f'  "items": {result.items},')
    lines.append(f'  "peakItems": {result.peak_items},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "adds": {result.adds},')
    lines.append(f'  "removes": {result.removes},')
    lines.append(f'  "solves": {result.solves},')
    lines.append(f'  "dpCells": {result.dp_cells},')
    lines.append(f'  "transitions": {result.transitions},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "lastCapacity": {last_capacity},')
    lines.append(f'  "lastValue": {last_value},')
    lines.append(f'  "lastWeight": {last_weight},')
    lines.append(f'  "lastChosen": {chosen}')
    lines.append("}")
    return "\n".join(lines) + "\n"
