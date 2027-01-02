"""Reading a script and parsing it into operations.

A script is bytes on disk (or in standard input) and operations in the
engine. The reading step decodes strict UTF-8 (one leading BOM dropped,
invalid bytes reported with their byte offset) and splits lines at LF, CRLF
or a bare CR. The parsing step turns each non-blank, non-comment line into
one :class:`Op`, or raises :class:`ScriptError` with a 1-based line and a
column counted in code points.

Line grammar (spaces and tabs separate tokens; only a line whose first
non-blank character is ``#`` is a comment)::

    add NAME START END [WEIGHT]
    remove NAME
    schedule
    weighted
    merge
    dump
    clear

Every interval name is a single non-blank token, so it never contains spaces
or tabs but may be any other text, including Korean, emoji, ``#`` or NUL.

``START`` and ``END`` are non-negative decimal integers of at most
9223372036854775807 (2^63 - 1), and ``START < END`` is validated at parse
time. ``WEIGHT`` is a non-negative decimal integer of at most 2^63 - 1 too
and defaults to ``1`` when omitted. Leading zeros are allowed; a sign, a
decimal point or any other character is a syntax error at the column of the
token. The ``START < END`` error points at the ``END`` token's column.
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

#: Largest endpoint or weight accepted: 2^63 - 1.
MAX_VALUE = 9223372036854775807

#: Weight of an interval added without one.
DEFAULT_WEIGHT = 1

#: Command name -> (minimum arguments, maximum arguments).
ARITY = {
    "add": (3, 4),
    "remove": (1, 1),
    "schedule": (0, 0),
    "weighted": (0, 0),
    "merge": (0, 0),
    "dump": (0, 0),
    "clear": (0, 0),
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
    start: int = 0
    end: int = 0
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


def parse_start(token: str, line: int, column: int) -> int:
    """Parses START: a non-negative int64 (0..9223372036854775807)."""
    return parse_non_negative(token, "start", MAX_VALUE, line, column)


def parse_end(token: str, line: int, column: int) -> int:
    """Parses END: a non-negative int64 (0..9223372036854775807)."""
    return parse_non_negative(token, "end", MAX_VALUE, line, column)


def parse_weight(token: str, line: int, column: int) -> int:
    """Parses WEIGHT: a non-negative int64 (0..9223372036854775807)."""
    return parse_non_negative(token, "weight", MAX_VALUE, line, column)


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

    minimum, maximum = arity
    tokens = _tokens(text, index)
    if len(tokens) < minimum:
        column = command_column + len(command)
        if minimum == 1:
            raise ScriptError(line, column, f"{command} requires an argument.")
        raise ScriptError(
            line, column, f"{command} requires {minimum} arguments."
        )
    if len(tokens) > maximum:
        token, column = tokens[maximum]
        raise ScriptError(line, column, f"unexpected argument '{token}'.")

    if command == "add":
        name = tokens[0][0]
        start_token, start_column = tokens[1]
        end_token, end_column = tokens[2]
        start = parse_start(start_token, line, start_column)
        end = parse_end(end_token, line, end_column)
        weight = DEFAULT_WEIGHT
        if len(tokens) == 4:
            weight_token, weight_column = tokens[3]
            weight = parse_weight(weight_token, line, weight_column)
        if start >= end:
            raise ScriptError(
                line,
                end_column,
                f"invalid interval: start {start} must be less than end {end}.",
            )
        return Op(
            kind=command,
            line=line,
            column=command_column,
            args=[name],
            start=start,
            end=end,
            weight=weight,
        )
    if command == "remove":
        return Op(
            kind=command,
            line=line,
            column=command_column,
            args=[tokens[0][0]],
        )
    return Op(kind=command, line=line, column=command_column)


def parse_script(source: Source) -> List[Op]:
    """Parses every line of *source*; the first problem stops the parse."""
    ops: List[Op] = []
    for number, text in enumerate(source.lines, start=1):
        op = parse_line(text, number)
        if op is not None:
            ops.append(op)
    return ops
