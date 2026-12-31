"""Reading a script and parsing it into operations.

A script is bytes on disk (or in standard input) and operations in the
engine. The reading step decodes strict UTF-8 (one leading BOM dropped,
invalid bytes reported with their byte offset) and splits lines at LF, CRLF
or a bare CR. The parsing step turns each non-blank, non-comment line into
one :class:`Op`, or raises :class:`ScriptError` with a 1-based line and a
column counted in code points.

Line grammar (spaces and tabs separate tokens; only a line whose first
non-blank character is ``#`` is a comment)::

    size N
    place ROW COL
    remove ROW COL
    solve
    count
    list [LIMIT]
    dump
    clear

Numbers are validated at parse time, at their token column:

* ``size N`` — an integer ``1..16`` (default before any ``size`` is 8);
* ``place ROW COL`` / ``remove ROW COL`` — 0-based row and column indices
  ``0..15``; whether they fit the current ``N x N`` board is checked when the
  command runs;
* ``list [LIMIT]`` — an integer ``1..1000``; omitted means 10.

Every number must be decimal digits only (no sign, no leading ``+``; leading
zeros are allowed).
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from typing import BinaryIO, List, NamedTuple, Optional, Tuple

from .errors import InputError, ScriptError
from .solver import (
    DEFAULT_LIST_LIMIT,
    MAX_LIST_LIMIT,
    MAX_SIZE,
)

#: Name used in messages when the script comes from standard input.
STDIN_NAME = "<stdin>"

#: The character a leading U+FEFF decodes to.
BOM = "\ufeff"

#: Characters that separate tokens on a script line.
BLANKS = " \t"

#: Largest 0-based row/column index accepted at parse time (MAX_SIZE - 1).
MAX_INDEX = MAX_SIZE - 1

#: Command name -> exact number of arguments, or -1 for 0..1 optional.
ARITY = {
    "size": 1,
    "place": 2,
    "remove": 2,
    "solve": 0,
    "count": 0,
    "list": -1,
    "dump": 0,
    "clear": 0,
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
    number: int = 0
    row: int = 0
    col: int = 0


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


def parse_non_negative(
    token: str, what: str, limit: int, line: int, column: int
) -> int:
    """Parses a non-negative decimal integer no larger than *limit*."""
    if not token or any(char < "0" or char > "9" for char in token):
        raise ScriptError(
            line,
            column,
            f"invalid {what} '{token}': expected a non-negative integer.",
        )
    value = 0
    for char in token:
        value = value * 10 + (ord(char) - 48)
        if value > limit:
            raise ScriptError(
                line,
                column,
                f"invalid {what} '{token}': exceeds {limit}.",
            )
    return value


def parse_size_token(token: str, line: int, column: int) -> int:
    """Parses the board size of ``size N``: an integer 1..16."""
    value = parse_non_negative(token, "size", MAX_SIZE, line, column)
    if value < 1:
        raise ScriptError(line, column, f"invalid size '{token}': must be at least 1.")
    return value


def parse_index_token(token: str, what: str, line: int, column: int) -> int:
    """Parses a 0-based row or column index 0..15 at parse time."""
    return parse_non_negative(token, what, MAX_INDEX, line, column)


def parse_limit_token(token: str, line: int, column: int) -> int:
    """Parses the LIMIT of ``list [LIMIT]``: an integer 1..1000."""
    value = parse_non_negative(token, "limit", MAX_LIST_LIMIT, line, column)
    if value < 1:
        raise ScriptError(line, column, f"invalid limit '{token}': must be at least 1.")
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

    if arity == -1:
        # `list [LIMIT]`: zero or one token.
        if len(tokens) > 1:
            token, column = tokens[1]
            raise ScriptError(line, column, f"unexpected argument '{token}'.")
        if not tokens:
            return Op(kind=command, line=line, column=command_column,
                      number=DEFAULT_LIST_LIMIT)
        token, column = tokens[0]
        limit = parse_limit_token(token, line, column)
        return Op(kind=command, line=line, column=command_column, number=limit)

    if len(tokens) < arity:
        column = command_column + len(command)
        if arity == 1:
            raise ScriptError(line, column, f"{command} requires an argument.")
        raise ScriptError(line, column, f"{command} requires {arity} arguments.")
    if len(tokens) > arity:
        token, column = tokens[arity]
        raise ScriptError(line, column, f"unexpected argument '{token}'.")

    if command == "size":
        token, column = tokens[0]
        size = parse_size_token(token, line, column)
        return Op(kind=command, line=line, column=command_column, number=size)

    if command == "place" or command == "remove":
        row_token, row_column = tokens[0]
        col_token, col_column = tokens[1]
        row = parse_index_token(row_token, "row", line, row_column)
        col = parse_index_token(col_token, "column", line, col_column)
        return Op(kind=command, line=line, column=command_column, row=row, col=col)

    return Op(kind=command, line=line, column=command_column)


def parse_script(source: Source) -> List[Op]:
    """Parses every line of *source*; the first problem stops the parse."""
    ops: List[Op] = []
    for number, text in enumerate(source.lines, start=1):
        op = parse_line(text, number)
        if op is not None:
            ops.append(op)
    return ops
