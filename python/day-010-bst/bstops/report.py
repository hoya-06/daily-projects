"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. Slots that do not apply to the plain variant print ``-``
  (``rotations``, ``ll``, ``rr``, ``lr`` and ``rl``).
* **JSON**: a pretty-printed object with the same numbers. The inapplicable
  slots are ``null``; ``keys`` is the current key set in ascending code-point
  order as a one-line array of quoted strings. Non-ASCII text stays readable;
  only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List

from .engine import RunResult, format_keys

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


def _render_keys_json(keys: List[str]) -> str:
    return "[" + ", ".join(json_quote(key) for key in keys) + "]"


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows = [
        ("variant", result.variant),
        ("nodes", str(result.nodes)),
        ("peakNodes", str(result.peak_nodes)),
        ("height", str(result.height)),
        ("leaves", str(result.leaves)),
        ("operations", str(result.operations)),
        ("inserts", str(result.inserts)),
        ("overwrites", str(result.overwrites)),
        ("deletes", str(result.deletes)),
        ("deletesLeaf", str(result.deletes_leaf)),
        ("deletesOneChild", str(result.deletes_one_child)),
        ("deletesTwoChildren", str(result.deletes_two_children)),
        ("lookups", str(result.lookups)),
        ("comparisons", str(result.comparisons)),
        ("rotations", "-" if result.rotations is None else str(result.rotations)),
        ("ll", "-" if result.ll is None else str(result.ll)),
        ("rr", "-" if result.rr is None else str(result.rr)),
        ("lr", "-" if result.lr is None else str(result.lr)),
        ("rl", "-" if result.rl is None else str(result.rl)),
        ("keys", format_keys(result.keys)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "variant": {json_quote(result.variant)},')
    lines.append(f'  "nodes": {result.nodes},')
    lines.append(f'  "peakNodes": {result.peak_nodes},')
    lines.append(f'  "height": {result.height},')
    lines.append(f'  "leaves": {result.leaves},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "inserts": {result.inserts},')
    lines.append(f'  "overwrites": {result.overwrites},')
    lines.append(f'  "deletes": {result.deletes},')
    lines.append(f'  "deletesLeaf": {result.deletes_leaf},')
    lines.append(f'  "deletesOneChild": {result.deletes_one_child},')
    lines.append(f'  "deletesTwoChildren": {result.deletes_two_children},')
    lines.append(f'  "lookups": {result.lookups},')
    lines.append(f'  "comparisons": {result.comparisons},')
    for name, value in (
        ("rotations", result.rotations),
        ("ll", result.ll),
        ("rr", result.rr),
        ("lr", result.lr),
        ("rl", result.rl),
    ):
        rendered = "null" if value is None else str(value)
        lines.append(f'  "{name}": {rendered},')
    lines.append(f'  "keys": {_render_keys_json(result.keys)}')
    lines.append("}")
    return "\n".join(lines) + "\n"
