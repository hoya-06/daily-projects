"""The outputs: the summary report and the value a query selects.

Laid out by rules written down here rather than by a formatting library, so the
Java and C versions can reproduce them byte for byte:

* the summary text pads its labels to 16 characters and puts one space after;
  the two key-count lines are indented two spaces and padded to 14, which puts
  their numbers in the same column;
* JSON is written with one object per line, keys in a fixed order, and
  non-ASCII text left readable;
* a section line reads ``section          [name] 3 keys``, with ``(global)`` for
  the unnamed section and a singular ``1 key`` when there is one.
"""

from __future__ import annotations

from typing import List

from .summary import Summary, preview
from .values import Value

#: Width of the summary labels.
LABEL_WIDTH = 16

#: Width of the indented key-count labels.
COUNT_LABEL_WIDTH = 14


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


def render_text(summary: Summary) -> str:
    """Renders the human-readable summary, ending with a newline."""
    lines: List[str] = [f"{'source':<{LABEL_WIDTH}} {name}" for name in summary.sources]
    lines.append(f"{'sections':<{LABEL_WIDTH}} {summary.section_count}")
    lines.append(f"{'keys':<{LABEL_WIDTH}} {summary.key_count}")
    lines.append(f"  {'global':<{COUNT_LABEL_WIDTH}} {summary.global_key_count}")
    lines.append(f"  {'section':<{COUNT_LABEL_WIDTH}} {summary.section_key_count}")
    lines.append(f"{'integers':<{LABEL_WIDTH}} {summary.type_counts['integer']}")
    lines.append(f"{'decimals':<{LABEL_WIDTH}} {summary.type_counts['decimal']}")
    lines.append(f"{'booleans':<{LABEL_WIDTH}} {summary.type_counts['boolean']}")
    lines.append(f"{'strings':<{LABEL_WIDTH}} {summary.type_counts['string']}")
    lines.append(f"{'overrides':<{LABEL_WIDTH}} {summary.overrides}")

    if summary.longest_key is None:
        lines.append(f"{'longestKey':<{LABEL_WIDTH}} -")
    else:
        lines.append(
            f"{'longestKey':<{LABEL_WIDTH}} {summary.longest_key_length}"
            f"  {json_quote(preview(summary.longest_key))}"
        )
    if summary.longest_value is None:
        lines.append(f"{'longestValue':<{LABEL_WIDTH}} -")
    else:
        lines.append(
            f"{'longestValue':<{LABEL_WIDTH}} {summary.longest_value_length}"
            f"  {json_quote(preview(summary.longest_value))}"
        )

    for name, count in summary.sections:
        label = "(global)" if name is None else f"[{name}]"
        noun = "key" if count == 1 else "keys"
        lines.append(f"{'section':<{LABEL_WIDTH}} {label} {count} {noun}")

    return "\n".join(lines) + "\n"


def render_json(summary: Summary) -> str:
    """Renders the same summary as JSON, ending with a newline."""
    sources = ", ".join(json_quote(name) for name in summary.sources)
    types = ", ".join(
        f"{json_quote(kind)}: {summary.type_counts[kind]}"
        for kind in ("integer", "decimal", "boolean", "string")
    )
    if summary.longest_key is None:
        longest_key = "null"
    else:
        longest_key = (
            '{"path": '
            + json_quote(summary.longest_key)
            + ", \"length\": "
            + str(summary.longest_key_length)
            + "}"
        )
    if summary.longest_value is None:
        longest_value = "null"
    else:
        longest_value = (
            '{"text": '
            + json_quote(summary.longest_value)
            + ", \"length\": "
            + str(summary.longest_value_length)
            + "}"
        )

    lines = [
        "{",
        f'  "sources": [{sources}],',
        f'  "sectionCount": {summary.section_count},',
        f'  "keyCount": {summary.key_count},',
        f'  "globalKeyCount": {summary.global_key_count},',
        f'  "sectionKeyCount": {summary.section_key_count},',
        f'  "typeCounts": {{{types}}},',
        f'  "overrides": {summary.overrides},',
        f'  "longestKey": {longest_key},',
        f'  "longestValue": {longest_value},',
    ]

    if not summary.sections:
        lines.append('  "sections": []')
    else:
        lines.append('  "sections": [')
        entries = []
        for name, count in summary.sections:
            label = "null" if name is None else json_quote(name)
            entries.append(f'    {{"name": {label}, "keys": {count}}}')
        lines.append(",\n".join(entries))
        lines.append("  ]")
    lines.append("}")
    return "\n".join(lines) + "\n"


def render_value(value: Value, as_json: bool) -> str:
    """Renders a selected value, ending with a newline.

    Without *as_json* every kind prints the text that was written: a string
    decoded, a number as its literal, a boolean as its word. With it the value
    becomes JSON, so a string is quoted and a number or boolean is bare.
    """
    if as_json and value.kind == "string":
        return json_quote(value.text) + "\n"
    return value.text + "\n"
