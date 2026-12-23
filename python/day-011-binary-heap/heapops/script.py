"""Reading a script and parsing it into operations.

A script is bytes on disk (or in standard input) and operations in the
engine. The reading step decodes strict UTF-8 (one leading BOM dropped,
invalid bytes reported with their byte offset) and splits lines at LF, CRLF
or a bare CR. The parsing step turns each non-blank, non-comment line into
one :class:`Op`, or raises :class:`ScriptError` with a 1-based line and a
column counted in code points.

Line grammar (spaces and tabs separate tokens; only a line whose first
non-blank character is ``#`` is a comment)::

    push KEY VALUE
    pop
    peek
    size
    empty
    clear
    contains KEY
    delete KEY
    build KEY=VALUE ...
    sort
    dump

KEY and VALUE are single non-blank tokens, so they never contain spaces or
tabs but may be any other text, including Korean, emoji, ``#``, ``=`` or NUL.
``build`` takes one or more ``KEY=VALUE`` tokens: the split happens at the
first ``=``, the key must not be empty and the value may be empty (``a=``).
An entry without ``=`` or without a key is a syntax error at the entry token.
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

#: Command name -> number of arguments (0 or 1 or 2; -1 for variadic build).
ARITY = {
    "push": 2,
    "pop": 0,
    "peek": 0,
    "size": 0,
    "empty": 0,
    "clear": 0,
    "contains": 1,
    "delete": 1,
    "build": -1,
    "sort": 0,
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
    key: Optional[str] = None
    value: Optional[str] = None
    pairs: List[Tuple[str, str]] = field(default_factory=list)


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


def _parse_build(
    line: int, column: int, tokens: List[Tuple[str, int]]
) -> Op:
    """Builds a ``build`` operation from one or more ``KEY=VALUE`` tokens."""
    if not tokens:
        raise ScriptError(line, column, "build requires at least one argument.")
    pairs: List[Tuple[str, str]] = []
    for token, token_column in tokens:
        equals = token.find("=")
        if equals <= 0:
            raise ScriptError(
                line,
                token_column,
                f"invalid build entry '{token}': expected KEY=VALUE.",
            )
        pairs.append((token[:equals], token[equals + 1 :]))
    return Op(kind="build", line=line, column=column, pairs=pairs)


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
        return _parse_build(line, command_column + len(command), tokens)

    if len(tokens) < arity:
        column = command_column + len(command)
        if arity == 2:
            message = f"{command} requires two arguments."
        else:
            message = f"{command} requires an argument."
        raise ScriptError(line, column, message)
    if len(tokens) > arity:
        token, column = tokens[arity]
        raise ScriptError(line, column, f"unexpected argument '{token}'.")
    if arity == 0:
        return Op(kind=command, line=line, column=command_column)
    key_token, _ = tokens[0]
    if arity == 1:
        return Op(kind=command, line=line, column=command_column, key=key_token)
    value_token, _ = tokens[1]
    return Op(
        kind=command,
        line=line,
        column=command_column,
        key=key_token,
        value=value_token,
    )


def parse_script(source: Source) -> List[Op]:
    """Parses every line of *source*; the first problem stops the parse."""
    ops: List[Op] = []
    for number, text in enumerate(source.lines, start=1):
        op = parse_line(text, number)
        if op is not None:
            ops.append(op)
    return ops
