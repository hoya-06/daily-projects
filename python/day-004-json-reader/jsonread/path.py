"""The ``--path`` query language: parsing a path and walking the tree.

A path is a non-empty sequence of segments:

* a **key** is one or more code points other than ``.``, ``[`` and ``]``;
* an **index** is ``[`` one or more ASCII digits ``]``, at most 2147483647.

Keys and indexes are joined with ``.`` or by adjacency: ``user.name``,
``items[0].price``, ``[2]``, ``a[0][1]``. The root value itself is spelled by
the empty path? No — the summary already reports the whole document, so an
empty path is a usage error.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Tuple, Union

from .errors import PathLookupError, PathSyntaxError
from .model import ArrayNode, Node, ObjectNode
from .parser import _quote

#: Largest index a path may name.
MAX_INDEX = 2147483647

_DELIMITERS = ".[]"


@dataclass(frozen=True)
class Key:
    """One object member name."""

    name: str


@dataclass(frozen=True)
class Index:
    """One array position."""

    position: int


Segment = Union[Key, Index]


def _is_digit(char: str) -> bool:
    return "0" <= char <= "9"


def parse_path(text: str) -> List[Segment]:
    """Turns a path string into segments, or raises :class:`PathSyntaxError`."""
    if text == "":
        raise PathSyntaxError("invalid path '': the path must not be empty.")

    chars = list(text)
    length = len(chars)
    segments: List[Segment] = []

    def fail(detail: str) -> PathSyntaxError:
        return PathSyntaxError(f"invalid path '{text}': {detail}")

    def parse_key_after_dot(index: int) -> List[Segment]:
        """Reads a key that must follow a dot at *index*, appending to segments."""
        if index >= length:
            raise fail(f"empty key at position {index + 1}.")
        if chars[index] in _DELIMITERS:
            raise fail(f"empty key at position {index + 1}.")
        return parse_key(index)

    def parse_key(start: int) -> List[Segment]:
        position = start
        while position < length and chars[position] not in _DELIMITERS:
            position += 1
        segments.append(Key("".join(chars[start:position])))
        return parse_after_segment(position)

    def parse_index(open_position: int) -> List[Segment]:
        position = open_position + 1
        if position >= length:
            raise fail(f"unterminated index at position {open_position + 1}.")
        if not _is_digit(chars[position]):
            raise fail(f"expected a digit at position {position + 1}.")
        digits_start = position
        value = 0
        while position < length and _is_digit(chars[position]):
            value = value * 10 + (ord(chars[position]) - 48)
            if value > MAX_INDEX:
                raise fail(f"index is too large at position {digits_start + 1}.")
            position += 1
        if position >= length:
            raise fail(f"unterminated index at position {open_position + 1}.")
        if chars[position] != "]":
            raise fail(f"unexpected '{chars[position]}' in index at position {position + 1}.")
        segments.append(Index(value))
        return parse_after_segment(position + 1)

    def parse_after_segment(position: int) -> List[Segment]:
        if position >= length:
            return segments
        char = chars[position]
        if char == ".":
            return parse_key_after_dot(position + 1)
        if char == "[":
            return parse_index(position)
        raise fail(f"unexpected '{char}' at position {position + 1}.")

    # The first segment may be a key or an index, but not a dot or a close bracket.
    if chars[0] == "[":
        return parse_index(0)
    if chars[0] == ".":
        raise fail("empty key at position 1.")
    if chars[0] == "]":
        raise fail("unexpected ']' at position 1.")
    return parse_key(0)


def _describe(segments: List[Segment]) -> str:
    """Rebuilds a path from segments for error messages that quote the path."""
    out = ""
    for index, segment in enumerate(segments):
        if isinstance(segment, Key):
            if index > 0:
                out += "."
            out += segment.name
        else:
            out += f"[{segment.position}]"
    return out


def lookup(root: Node, segments: List[Segment], path_text: str) -> Node:
    """Walks *root* along *segments*, or raises :class:`PathLookupError`."""
    node = root
    for segment in segments:
        if isinstance(segment, Key):
            if not isinstance(node, ObjectNode):
                raise PathLookupError(
                    f"path '{path_text}': cannot look up key {_quote(segment.name)} "
                    f"on a value of type {node.kind}."
                )
            found = None
            for name, value in node.members:
                if name == segment.name:
                    found = value
                    break
            if found is None:
                raise PathLookupError(
                    f"path '{path_text}': key {_quote(segment.name)} was not found."
                )
            node = found
        else:
            if not isinstance(node, ArrayNode):
                raise PathLookupError(
                    f"path '{path_text}': cannot look up index [{segment.position}] "
                    f"on a value of type {node.kind}."
                )
            if segment.position >= len(node.elements):
                raise PathLookupError(
                    f"path '{path_text}': index {segment.position} is out of range "
                    f"(array length {len(node.elements)})."
                )
            node = node.elements[segment.position]
    return node


def format_segments(segments: List[Segment]) -> str:
    """A readable spelling of parsed segments, used by tests."""
    return _describe(segments)
