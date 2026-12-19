"""Reading the input bytes and splitting them into lines.

A text file is bytes on disk (or in standard input) and lines in the diff
engine. The step between the two is allowed to fail, and when it does it says
where: the byte offset of the first sequence that is not valid UTF-8. One
leading byte-order mark is dropped, because editors add one on purpose and it
is not part of the text.

A line ends at LF (``\\n``), CRLF (``\\r\\n``) or a bare CR (``\\r``). The
terminator is not part of the line's text; instead every line remembers
whether it had one. That flag is what turns into the unified diff marker
``\\ No newline at end of file``, and it is part of line equality, so ``a``
with and without a final newline are different lines.
"""

from __future__ import annotations

import sys
from typing import BinaryIO, List, NamedTuple, Optional, Tuple

from .errors import InputError

#: Name used in reports and messages when the input comes from standard input.
STDIN_NAME = "<stdin>"

#: The character a leading U+FEFF decodes to.
BOM = "\ufeff"


class Line(NamedTuple):
    """One line of text without its terminator, and whether it had one."""

    text: str
    newline: bool


class TextFile(NamedTuple):
    """A decoded input: the name to show and its lines."""

    name: str
    lines: List[Line]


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


def split_lines(text: str) -> List[Line]:
    """Splits *text* at LF, CRLF and bare CR, keeping each line's flag.

    A trailing terminator does not start an extra empty line, and an empty
    text has no lines at all.
    """
    lines: List[Line] = []
    start = 0
    index = 0
    length = len(text)
    while index < length:
        char = text[index]
        if char == "\n":
            lines.append(Line(text[start:index], True))
            index += 1
            start = index
        elif char == "\r":
            lines.append(Line(text[start:index], True))
            index += 1
            if index < length and text[index] == "\n":
                index += 1
            start = index
        else:
            index += 1
    if start < length:
        lines.append(Line(text[start:], False))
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


def read_text_file(source: str, stdin: Optional[BinaryIO] = None) -> TextFile:
    """Reads *source*, decodes it strictly and splits it into lines."""
    name, data = read_bytes(source, stdin)
    text = decode_utf8(data, name)
    return TextFile(name, split_lines(text))
