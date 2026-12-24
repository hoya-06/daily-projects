"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. The last row, ``words``, lists every stored word in Unicode
  code-point order as ``[w1, w2]``.
* **JSON**: a pretty-printed object with the same numbers; ``words`` is a
  one-line array of JSON strings in code-point order. Non-ASCII text stays
  readable; only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List, Tuple

from .engine import RunResult, format_words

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


def _render_words_json(words: List[str]) -> str:
    return "[" + ", ".join(json_quote(word) for word in words) + "]"


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("size", str(result.size)),
        ("peakSize", str(result.peak_size)),
        ("nodes", str(result.nodes)),
        ("peakNodes", str(result.peak_nodes)),
        ("height", str(result.height)),
        ("operations", str(result.operations)),
        ("inserts", str(result.inserts)),
        ("duplicates", str(result.duplicates)),
        ("deletes", str(result.deletes)),
        ("prunedNodes", str(result.pruned_nodes)),
        ("lookups", str(result.lookups)),
        ("builds", str(result.builds)),
        ("charsVisited", str(result.chars_visited)),
        ("words", format_words(result.words)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "size": {result.size},')
    lines.append(f'  "peakSize": {result.peak_size},')
    lines.append(f'  "nodes": {result.nodes},')
    lines.append(f'  "peakNodes": {result.peak_nodes},')
    lines.append(f'  "height": {result.height},')
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "inserts": {result.inserts},')
    lines.append(f'  "duplicates": {result.duplicates},')
    lines.append(f'  "deletes": {result.deletes},')
    lines.append(f'  "prunedNodes": {result.pruned_nodes},')
    lines.append(f'  "lookups": {result.lookups},')
    lines.append(f'  "builds": {result.builds},')
    lines.append(f'  "charsVisited": {result.chars_visited},')
    lines.append(f'  "words": {_render_words_json(result.words)}')
    lines.append("}")
    return "\n".join(lines) + "\n"
