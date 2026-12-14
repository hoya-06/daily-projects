"""Reading the input and decoding it strictly.

The input is read as bytes and decoded as UTF-8 with errors *reported*, never
replaced: a mis-encoded file is a problem the user should hear about, not
something to paper over with replacement characters. The byte offset in the
error is the offset the C version reports for the same file.
"""

from __future__ import annotations

import sys
from typing import BinaryIO, Optional, Tuple

from .errors import InputError

#: Name used in reports when the input comes from standard input.
STDIN_NAME = "<stdin>"


def decode_utf8(data: bytes, name: str) -> str:
    """Decode *data* as UTF-8, raising :class:`InputError` when it is not."""
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise InputError(
            f"'{name}' is not valid UTF-8 (byte offset {exc.start})."
        ) from exc


def read_bytes(source: str, stdin: Optional[BinaryIO] = None) -> Tuple[str, bytes]:
    """Return ``(display name, bytes)`` for a path or for ``-`` (standard input)."""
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
    """Read *source* and return ``(display name, decoded text)``."""
    name, data = read_bytes(source, stdin)
    return name, decode_utf8(data, name)
