"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastCodeLength`` shows ``-`` until an ``encode`` has
  completed (and after ``clear``).
* **JSON**: a pretty-printed object with the same fields; the absent length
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
        ("builds", str(result.builds)),
        ("heapPushes", str(result.heap_pushes)),
        ("heapPops", str(result.heap_pops)),
        ("comparisons", str(result.comparisons)),
        ("merges", str(result.merges)),
        ("encodes", str(result.encodes)),
        ("decodes", str(result.decodes)),
        ("encodedBits", str(result.encoded_bits)),
        ("decodedChars", str(result.decoded_chars)),
        ("symbolCount", str(result.symbol_count)),
        ("treeNodes", str(result.tree_nodes)),
        ("lastCodeLength", _number(result.last_code_length)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_code_length = (
        "null" if result.last_code_length is None else str(result.last_code_length)
    )
    lines: List[str] = ["{"]
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "builds": {result.builds},')
    lines.append(f'  "heapPushes": {result.heap_pushes},')
    lines.append(f'  "heapPops": {result.heap_pops},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "merges": {result.merges},')
    lines.append(f'  "encodes": {result.encodes},')
    lines.append(f'  "decodes": {result.decodes},')
    lines.append(f'  "encodedBits": {result.encoded_bits},')
    lines.append(f'  "decodedChars": {result.decoded_chars},')
    lines.append(f'  "symbolCount": {result.symbol_count},')
    lines.append(f'  "treeNodes": {result.tree_nodes},')
    lines.append(f'  "lastCodeLength": {last_code_length}')
    lines.append("}")
    return "\n".join(lines) + "\n"
