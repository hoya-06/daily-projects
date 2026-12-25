"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. The last row, ``vertexNames``, lists every vertex in Unicode
  code-point order as ``[a, b]``.
* **JSON**: a pretty-printed object with the same numbers; ``vertexNames`` is
  a one-line array of JSON strings in code-point order. Non-ASCII text stays
  readable; only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List, Tuple

from .engine import RunResult, format_names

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


def _render_names_json(names: List[str]) -> str:
    return "[" + ", ".join(json_quote(name) for name in names) + "]"


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("variant", result.variant),
        ("vertices", str(result.vertices)),
        ("peakVertices", str(result.peak_vertices)),
        ("edges", str(result.edges)),
        ("peakEdges", str(result.peak_edges)),
        ("operations", str(result.operations)),
        ("adds", str(result.adds)),
        ("removes", str(result.removes)),
        ("lookups", str(result.lookups)),
        ("traversals", str(result.traversals)),
        ("dijkstraRuns", str(result.dijkstra_runs)),
        ("relaxations", str(result.relaxations)),
        ("heapPushes", str(result.heap_pushes)),
        ("heapPops", str(result.heap_pops)),
        ("vertexNames", format_names(result.vertex_names)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "variant": {json_quote(result.variant)},')
    lines.append(f'  "vertices": {result.vertices},')
    lines.append(f'  "peakVertices": {result.peak_vertices},')
    lines.append(f'  "edges": {result.edges},')
    lines.append(f'  "peakEdges": {result.peak_edges},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "adds": {result.adds},')
    lines.append(f'  "removes": {result.removes},')
    lines.append(f'  "lookups": {result.lookups},')
    lines.append(f'  "traversals": {result.traversals},')
    lines.append(f'  "dijkstraRuns": {result.dijkstra_runs},')
    lines.append(f'  "relaxations": {result.relaxations},')
    lines.append(f'  "heapPushes": {result.heap_pushes},')
    lines.append(f'  "heapPops": {result.heap_pops},')
    lines.append(f'  "vertexNames": {_render_names_json(result.vertex_names)}')
    lines.append("}")
    return "\n".join(lines) + "\n"
