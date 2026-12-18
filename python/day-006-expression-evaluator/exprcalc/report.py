"""Rendering results: one per line, or as JSON.

Laid out by rules written down here rather than by a formatting library, so
the Java and C versions reproduce them byte for byte:

* plain text: one formatted result per line, nothing else; a program of
  assignments only prints nothing;
* JSON: an object with ``results`` (an array of the formatted values as
  strings) and ``variables`` (an object of name to formatted value, names
  sorted in code point order). An empty array or object stays on one line.
"""

from __future__ import annotations

from typing import Dict, List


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


def render_text(results: List[str]) -> str:
    """Renders the results as plain text, each on its own line."""
    return "".join(result + "\n" for result in results)


def render_json(results: List[str], variables: Dict[str, str]) -> str:
    """Renders results and variables as JSON, ending with a newline."""
    lines: List[str] = ["{"]
    if results:
        lines.append('  "results": [')
        entries = [f"    {json_quote(result)}" for result in results]
        lines.append(",\n".join(entries))
        lines.append("  ],")
    else:
        lines.append('  "results": [],')

    if variables:
        lines.append('  "variables": {')
        entries = [
            f"    {json_quote(name)}: {json_quote(variables[name])}"
            for name in sorted(variables)
        ]
        lines.append(",\n".join(entries))
        lines.append("  }")
    else:
        lines.append('  "variables": {}')
    lines.append("}")
    return "\n".join(lines) + "\n"
