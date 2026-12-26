"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastMstWeight`` shows ``-`` until an ``mst`` command has
  run (and after ``clear``).
* **JSON**: a pretty-printed object with the same numbers; ``lastMstWeight``
  is ``null`` until an ``mst`` command has run. No other text is emitted, so
  the two reports contain ASCII only.
"""

from __future__ import annotations

from typing import List, Tuple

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


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    last_weight = "-" if result.last_mst_weight is None else str(result.last_mst_weight)
    rows: List[Tuple[str, str]] = [
        ("vertices", str(result.vertices)),
        ("peakVertices", str(result.peak_vertices)),
        ("edges", str(result.edges)),
        ("componentCount", str(result.component_count)),
        ("operations", str(result.operations)),
        ("adds", str(result.adds)),
        ("unions", str(result.unions)),
        ("noops", str(result.noops)),
        ("finds", str(result.finds)),
        ("findSteps", str(result.find_steps)),
        ("pathCompressions", str(result.path_compressions)),
        ("mstRuns", str(result.mst_runs)),
        ("sorts", str(result.sorts)),
        ("comparisons", str(result.comparisons)),
        ("edgesExamined", str(result.edges_examined)),
        ("edgesAccepted", str(result.edges_accepted)),
        ("lastMstWeight", last_weight),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_weight = "null" if result.last_mst_weight is None else str(result.last_mst_weight)
    lines: List[str] = ["{"]
    lines.append(f'  "vertices": {result.vertices},')
    lines.append(f'  "peakVertices": {result.peak_vertices},')
    lines.append(f'  "edges": {result.edges},')
    lines.append(f'  "componentCount": {result.component_count},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "adds": {result.adds},')
    lines.append(f'  "unions": {result.unions},')
    lines.append(f'  "noops": {result.noops},')
    lines.append(f'  "finds": {result.finds},')
    lines.append(f'  "findSteps": {result.find_steps},')
    lines.append(f'  "pathCompressions": {result.path_compressions},')
    lines.append(f'  "mstRuns": {result.mst_runs},')
    lines.append(f'  "sorts": {result.sorts},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "edgesExamined": {result.edges_examined},')
    lines.append(f'  "edgesAccepted": {result.edges_accepted},')
    lines.append(f'  "lastMstWeight": {last_weight}')
    lines.append("}")
    return "\n".join(lines) + "\n"
