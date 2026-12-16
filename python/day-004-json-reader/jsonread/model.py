"""The JSON value tree.

A parsed document is a tree of six node kinds, one per JSON value type. The
model is deliberately small and immutable: object members keep their document
order in a tuple of ``(name, node)`` pairs, and a number keeps the literal text
it was written as rather than becoming a ``float`` — ``0.1``, ``1e400`` and
``12345678901234567890`` would lose digits or overflow, and the summary has to
report the number someone actually wrote.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Optional, Tuple

#: The six value kinds, in the fixed order the reports print them.
KINDS = ("object", "array", "string", "number", "boolean", "null")


@dataclass(frozen=True)
class ObjectNode:
    """A JSON object: member names in document order, duplicates already rejected."""

    members: Tuple[Tuple[str, "Node"], ...]

    @property
    def kind(self) -> str:
        return "object"


@dataclass(frozen=True)
class ArrayNode:
    """A JSON array: elements in document order."""

    elements: Tuple["Node", ...]

    @property
    def kind(self) -> str:
        return "array"


@dataclass(frozen=True)
class StringNode:
    """A JSON string, held as the decoded text."""

    value: str

    @property
    def kind(self) -> str:
        return "string"


@dataclass(frozen=True)
class NumberNode:
    """A JSON number, held as its original literal text."""

    literal: str

    @property
    def kind(self) -> str:
        return "number"


@dataclass(frozen=True)
class BooleanNode:
    """``true`` or ``false``."""

    value: bool

    @property
    def kind(self) -> str:
        return "boolean"


@dataclass(frozen=True)
class NullNode:
    """``null``."""

    @property
    def kind(self) -> str:
        return "null"


#: Every node type, for callers that only need the union.
Node = (
    ObjectNode
    | ArrayNode
    | StringNode
    | NumberNode
    | BooleanNode
    | NullNode
)

__all__ = [
    "ArrayNode",
    "BooleanNode",
    "KINDS",
    "Node",
    "NullNode",
    "NumberNode",
    "ObjectNode",
    "StringNode",
]
