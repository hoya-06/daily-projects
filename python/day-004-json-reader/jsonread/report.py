"""The outputs: the summary report and the selected value.

Laid out by rules written down here rather than by a formatting library, so
the Java and C versions can reproduce them byte for byte:

* the summary text pads its labels to 13 characters and puts one space after;
  the six kind counts are indented two spaces and padded to 11;
* JSON is written with one object per line, keys in a fixed order, and
  non-ASCII text left readable;
* a selected container is printed as compact JSON: no whitespace, document
  order preserved, every string escaped by the same hand-written function.
"""

from __future__ import annotations

from typing import List

from .model import (
    ArrayNode,
    BooleanNode,
    KINDS,
    Node,
    NullNode,
    NumberNode,
    ObjectNode,
    StringNode,
)
from .summary import Summary

#: Width of the summary labels.
LABEL_WIDTH = 13

#: Width of the kind labels under the counts.
KIND_LABEL_WIDTH = 11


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


def render_summary_text(summary: Summary) -> str:
    """Renders the human-readable summary, ending with a newline."""
    lines: List[str] = [
        f"{'input':<{LABEL_WIDTH}} {summary.source}",
        f"{'root':<{LABEL_WIDTH}} {summary.root_kind}",
        f"{'depth':<{LABEL_WIDTH}} {summary.depth}",
        f"{'nodes':<{LABEL_WIDTH}} {summary.nodes}",
    ]
    for kind in KINDS:
        lines.append(f"  {kind:<{KIND_LABEL_WIDTH}} {summary.counts[kind]}")

    if summary.longest_length is None:
        lines.append(f"{'longestString':<{LABEL_WIDTH}} -")
    else:
        lines.append(
            f"{'longestString':<{LABEL_WIDTH}} {summary.longest_length}  "
            f"{json_quote(summary.longest_preview or '')}"
        )

    lines.append(
        f"{'minNumber':<{LABEL_WIDTH}} "
        f"{summary.min_number if summary.min_number is not None else '-'}"
    )
    lines.append(
        f"{'maxNumber':<{LABEL_WIDTH}} "
        f"{summary.max_number if summary.max_number is not None else '-'}"
    )
    return "\n".join(lines) + "\n"


def render_summary_json(summary: Summary) -> str:
    """Renders the same summary as JSON, ending with a newline."""
    counts = ", ".join(f"{json_quote(kind)}: {summary.counts[kind]}" for kind in KINDS)
    if summary.longest_length is None:
        longest = "null"
    else:
        longest = (
            '{"length": '
            + str(summary.longest_length)
            + ', "preview": '
            + json_quote(summary.longest_preview or "")
            + "}"
        )
    min_number = "null" if summary.min_number is None else json_quote(summary.min_number)
    max_number = "null" if summary.max_number is None else json_quote(summary.max_number)

    lines = [
        "{",
        f'  "input": {json_quote(summary.source)},',
        f'  "root": {json_quote(summary.root_kind)},',
        f'  "depth": {summary.depth},',
        f'  "nodes": {summary.nodes},',
        f'  "counts": {{{counts}}},',
        f'  "longestString": {longest},',
        f'  "minNumber": {min_number},',
        f'  "maxNumber": {max_number}',
        "}",
    ]
    return "\n".join(lines) + "\n"


def render_compact(node: Node) -> str:
    """Renders *node* as compact JSON, preserving number literals and key order."""
    if isinstance(node, ObjectNode):
        parts = [
            json_quote(name) + ":" + render_compact(value)
            for name, value in node.members
        ]
        return "{" + ",".join(parts) + "}"
    if isinstance(node, ArrayNode):
        return "[" + ",".join(render_compact(element) for element in node.elements) + "]"
    if isinstance(node, StringNode):
        return json_quote(node.value)
    if isinstance(node, NumberNode):
        return node.literal
    if isinstance(node, BooleanNode):
        return "true" if node.value else "false"
    if isinstance(node, NullNode):
        return "null"
    raise TypeError(f"unknown node type: {type(node).__name__}")


def render_selected(node: Node, as_json: bool) -> str:
    """Renders the value a ``--path`` query selected, ending with a newline.

    With *as_json* the value is always compact JSON. Without it, a string is
    printed as its decoded text, a number as its literal, a boolean or null as
    its word, and a container as compact JSON.
    """
    if as_json:
        return render_compact(node) + "\n"
    if isinstance(node, StringNode):
        return node.value + "\n"
    if isinstance(node, NumberNode):
        return node.literal + "\n"
    if isinstance(node, BooleanNode):
        return ("true" if node.value else "false") + "\n"
    if isinstance(node, NullNode):
        return "null\n"
    return render_compact(node) + "\n"
