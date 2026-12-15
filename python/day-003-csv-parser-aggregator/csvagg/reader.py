"""Reading the input and decoding it strictly.

A CSV file is bytes; the program works on text. The step between the two is
allowed to fail, and when it does it says where: the byte offset of the first
sequence that is not valid UTF-8. Reading a CP949 file by mistake is the most
common way a Korean CSV goes wrong, and a message with an offset in it turns
that from a mystery into a fix.
"""

from __future__ import annotations

import sys
from typing import BinaryIO, Optional, Tuple

from .errors import InputError

#: Name used in reports when the input comes from standard input.
STDIN_NAME = "<stdin>"


def decode_utf8(data: bytes, name: str) -> str:
    """Decodes *data* as UTF-8, raising :class:`InputError` when it is not."""
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise InputError(
            f"'{name}' is not valid UTF-8 (byte offset {exc.start})."
        ) from exc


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


def read_text(source: str, stdin: Optional[BinaryIO] = None) -> Tuple[str, str]:
    """Reads *source* and returns ``(display name, decoded text)``."""
    name, data = read_bytes(source, stdin)
    return name, decode_utf8(data, name)
