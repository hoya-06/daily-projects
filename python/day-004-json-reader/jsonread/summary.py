"""Deterministic summary of a JSON tree.

The summary reports:

* the root value's kind and the total number of value nodes;
* the count of each of the six kinds;
* the depth of the deepest node, with the root at depth 1;
* the longest string value (decoded, measured in code points), keeping the
  first one in document order when several tie, with a preview of at most 32
  code points followed by ``…`` when truncated;
* the smallest and largest number by exact mathematical value, reported as
  the literal text of the first occurrence on a tie.

Object member names are not counted as string nodes and take no part in the
longest-string choice; every value is visited in document order: the members
of an object in the order written, the elements of an array from left to
right.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, Optional, Tuple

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
from .numbers import compare_numbers

#: Code points shown in a longest-string preview before the ellipsis.
PREVIEW_LIMIT = 32

#: Appended to a preview that was cut.
ELLIPSIS = "…"


@dataclass(frozen=True)
class Summary:
    """Everything the summary report prints."""

    source: str
    root_kind: str
    depth: int
    nodes: int
    counts: Dict[str, int]
    longest_length: Optional[int]
    longest_preview: Optional[str]
    min_number: Optional[str]
    max_number: Optional[str]


def summarize(root: Node, source: str) -> Summary:
    """Computes the summary of *root*, naming the input *source*."""
    counts = {kind: 0 for kind in KINDS}
    deepest = 0
    longest_length = -1
    longest_text: Optional[str] = None
    min_number: Optional[str] = None
    max_number: Optional[str] = None

    def visit(node: Node, depth: int) -> None:
        nonlocal deepest, longest_length, longest_text, min_number, max_number
        counts[node.kind] += 1
        if depth > deepest:
            deepest = depth

        if isinstance(node, StringNode):
            size = len(node.value)
            if size > longest_length:
                longest_length = size
                longest_text = node.value
        elif isinstance(node, NumberNode):
            if min_number is None or compare_numbers(node.literal, min_number) < 0:
                min_number = node.literal
            if max_number is None or compare_numbers(node.literal, max_number) > 0:
                max_number = node.literal
        elif isinstance(node, ObjectNode):
            for _, value in node.members:
                visit(value, depth + 1)
        elif isinstance(node, ArrayNode):
            for value in node.elements:
                visit(value, depth + 1)

    visit(root, 1)

    if longest_text is None:
        longest_length_value: Optional[int] = None
        longest_preview_value: Optional[str] = None
    else:
        preview = longest_text
        if len(preview) > PREVIEW_LIMIT:
            preview = preview[:PREVIEW_LIMIT] + ELLIPSIS
        longest_length_value = len(longest_text)
        longest_preview_value = preview

    return Summary(
        source=source,
        root_kind=root.kind,
        depth=deepest,
        nodes=sum(counts.values()),
        counts=counts,
        longest_length=longest_length_value,
        longest_preview=longest_preview_value,
        min_number=min_number,
        max_number=max_number,
    )
