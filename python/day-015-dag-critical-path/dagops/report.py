"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastDuration`` shows ``-`` until a ``schedule`` or
  ``criticalPath`` command has run (and after ``clear``); ``lastOrder`` and
  ``lastCriticalPath`` show ``[a, b]`` lists or ``-`` until a run has
  produced them (and after ``clear``).
* **JSON**: a pretty-printed object with the same fields; absent values are
  ``null`` and name lists are one-line arrays of JSON strings. Non-ASCII text
  stays readable; only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List, Optional, Sequence, Tuple

from .engine import RunResult
from .graph import format_names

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


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    last_duration = "-" if result.last_duration is None else str(result.last_duration)
    rows: List[Tuple[str, str]] = [
        ("vertices", str(result.vertices)),
        ("peakVertices", str(result.peak_vertices)),
        ("edges", str(result.edges)),
        ("peakEdges", str(result.peak_edges)),
        ("operations", str(result.operations)),
        ("adds", str(result.adds)),
        ("topoRuns", str(result.topo_runs)),
        ("scheduleRuns", str(result.schedule_runs)),
        ("criticalRuns", str(result.critical_runs)),
        ("heapPushes", str(result.heap_pushes)),
        ("heapPops", str(result.heap_pops)),
        ("comparisons", str(result.comparisons)),
        ("edgesExamined", str(result.edges_examined)),
        ("lastDuration", last_duration),
        ("lastOrder", _names_stats(result.last_order)),
        ("lastCriticalPath", _names_stats(result.last_critical_path)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_duration = "null" if result.last_duration is None else str(result.last_duration)
    order = "null" if result.last_order is None else _names_json(result.last_order)
    critical = (
        "null"
        if result.last_critical_path is None
        else _names_json(result.last_critical_path)
    )
    lines: List[str] = ["{"]
    lines.append(f'  "vertices": {result.vertices},')
    lines.append(f'  "peakVertices": {result.peak_vertices},')
    lines.append(f'  "edges": {result.edges},')
    lines.append(f'  "peakEdges": {result.peak_edges},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "adds": {result.adds},')
    lines.append(f'  "topoRuns": {result.topo_runs},')
    lines.append(f'  "scheduleRuns": {result.schedule_runs},')
    lines.append(f'  "criticalRuns": {result.critical_runs},')
    lines.append(f'  "heapPushes": {result.heap_pushes},')
    lines.append(f'  "heapPops": {result.heap_pops},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "edgesExamined": {result.edges_examined},')
    lines.append(f'  "lastDuration": {last_duration},')
    lines.append(f'  "lastOrder": {order},')
    lines.append(f'  "lastCriticalPath": {critical}')
    lines.append("}")
    return "\n".join(lines) + "\n"
