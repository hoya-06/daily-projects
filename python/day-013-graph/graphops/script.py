"""Reading a script and parsing it into operations.

A script is bytes on disk (or in standard input) and operations in the
engine. The reading step decodes strict UTF-8 (one leading BOM dropped,
invalid bytes reported with their byte offset) and splits lines at LF, CRLF
or a bare CR. The parsing step turns each non-blank, non-comment line into
one :class:`Op`, or raises :class:`ScriptError` with a 1-based line and a
column counted in code points.

Line grammar (spaces and tabs separate tokens; only a line whose first
non-blank character is ``#`` is a comment)::

    addVertex V
    addEdge U V W
    removeEdge U V
    hasEdge U V
    neighbors V
    degree V
    vertices
    edges
    empty
    clear
    bfs START
    dfs START
    connected A B
    components
    distances START
    shortestPath START END
    dump

Every vertex argument is a single non-blank token, so it never contains
spaces or tabs but may be any other text, including Korean, emoji, ``#`` or
NUL. ``W`` is a non-negative decimal integer of at most
9223372036854775807 (2^63 - 1); leading zeros are allowed, a sign, a decimal
point or any other character is a syntax error at the column of ``W``.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass, field
from typing import BinaryIO, List, NamedTuple, Optional, Tuple

from .errors import InputError, ScriptError

#: Name used in messages when the script comes from standard input.
STDIN_NAME = "<stdin>"

#: The character a leading U+FEFF decodes to.
BOM = "\ufeff"

#: Characters that separate tokens on a script line.
BLANKS = " \t"

#: Largest weight accepted by ``addEdge``: 2^63 - 1.
MAX_WEIGHT = 9223372036854775807

#: Command name -> exact number of arguments.
ARITY = {
    "addVertex": 1,
    "addEdge": 3,
    "removeEdge": 2,
    "hasEdge": 2,
    "neighbors": 1,
    "degree": 1,
    "vertices": 0,
    "edges": 0,
    "empty": 0,
    "clear": 0,
    "bfs": 1,
    "dfs": 1,
    "connected": 2,
    "components": 0,
    "distances": 1,
    "shortestPath": 2,
    "dump": 0,
}


class Source(NamedTuple):
    """A decoded script: the name to show and its lines without terminators."""

    name: str
    lines: List[str]


@dataclass
class Op:
    """One parsed operation and the position of its command."""

    kind: str
    line: int
    column: int
    args: List[str] = field(default_factory=list)
    weight: int = 0


def decode_utf8(data: bytes, name: str) -> str:
    """Decodes *data* as UTF-8, raising :class:`InputError` when it is not."""
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise InputError(
            f"'{name}' is not valid UTF-8 (byte offset {exc.start})."
        ) from exc
    if text.startswith(BOM):
        return text[1:]
    return text


def split_lines(text: str) -> List[str]:
    """Splits *text* at LF, CRLF and bare CR; no extra line after a trailing one."""
    lines: List[str] = []
    start = 0
    index = 0
    length = len(text)
    while index < length:
        char = text[index]
        if char == "\n":
            lines.append(text[start:index])
            index += 1
            start = index
        elif char == "\r":
            lines.append(text[start:index])
            index += 1
            if index < length and text[index] == "\n":
                index += 1
            start = index
        else:
            index += 1
    if start < length:
        lines.append(text[start:])
    return lines


def read_bytes(source: str, stdin: Optional[BinaryIO] = None) -> Tuple[str, bytes]:
    """Returns ``(display name, bytes)`` for a path or for ``-`` (standard input)."""
    if source == "-":
        stream = sys.stdin.buffer if stdin is None else stdin
        try:
            return STDIN_NAME, stream.read()
        except OSError as exc:
            raise InputError(
                f"cannot read {STDIN_NAME}: {exc.strerror or exc}"
            ) from exc

    try:
        with open(source, "rb") as handle:
            return source, handle.read()
    except OSError as exc:
        reason = exc.strerror or str(exc)
        raise InputError(f"cannot read '{source}': {reason}") from exc


def read_script(source: str, stdin: Optional[BinaryIO] = None) -> Source:
    """Reads *source*, decodes it strictly and splits it into lines."""
    name, data = read_bytes(source, stdin)
    return Source(name, split_lines(decode_utf8(data, name)))


def _tokens(text: str, start: int) -> List[Tuple[str, int]]:
    """Splits ``text[start:]`` into tokens, each with its 1-based column."""
    result: List[Tuple[str, int]] = []
    index = start
    length = len(text)
    while True:
        while index < length and text[index] in BLANKS:
            index += 1
        if index >= length:
            return result
        token_start = index
        while index < length and text[index] not in BLANKS:
            index += 1
        result.append((text[token_start:index], token_start + 1))


def parse_weight(token: str, line: int, column: int) -> int:
    """Parses a non-negative int64 weight, or raises :class:`ScriptError`."""
    if not token or any(char < "0" or char > "9" for char in token):
        raise ScriptError(
            line,
            column,
            f"invalid weight '{token}': expected a non-negative integer.",
        )
    value = 0
    for char in token:
        value = value * 10 + (ord(char) - 48)
        if value > MAX_WEIGHT:
            raise ScriptError(
                line,
                column,
                f"invalid weight '{token}': exceeds {MAX_WEIGHT}.",
            )
    return value


def parse_line(text: str, line: int) -> Optional[Op]:
    """Parses one line, returning ``None`` for a blank or comment line."""
    index = 0
    length = len(text)
    while index < length and text[index] in BLANKS:
        index += 1
    if index >= length or text[index] == "#":
        return None

    command_start = index
    while index < length and text[index] not in BLANKS:
        index += 1
    command = text[command_start:index]
    command_column = command_start + 1

    arity = ARITY.get(command)
    if arity is None:
        raise ScriptError(line, command_column, f"unknown command '{command}'.")

    tokens = _tokens(text, index)
    if len(tokens) < arity:
        column = command_column + len(command)
        if arity == 1:
            raise ScriptError(line, column, f"{command} requires an argument.")
        raise ScriptError(line, column, f"{command} requires {arity} arguments.")
    if len(tokens) > arity:
        token, column = tokens[arity]
        raise ScriptError(line, column, f"unexpected argument '{token}'.")

    args = [token for token, _ in tokens]
    weight = 0
    if command == "addEdge":
        weight_token, weight_column = tokens[2]
        weight = parse_weight(weight_token, line, weight_column)
        args = args[:2]
    return Op(kind=command, line=line, column=command_column, args=args, weight=weight)


def parse_script(source: Source) -> List[Op]:
    """Parses every line of *source*; the first problem stops the parse."""
    ops: List[Op] = []
    for number, text in enumerate(source.lines, start=1):
        op = parse_line(text, number)
        if op is not None:
            ops.append(op)
    return ops
