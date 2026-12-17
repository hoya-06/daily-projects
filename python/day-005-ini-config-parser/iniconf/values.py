"""The four kinds a configuration value can have, and how a bare value gets one.

A value keeps the text that was written; typing is lexical, so nothing is
converted and nothing is rounded. A quoted value is always a string, and a
bare value becomes a boolean, an integer or a decimal only when it is exactly
one of those literals. Everything else — including text that merely starts
like a number, such as ``8kb`` or ``007`` — stays a string.
"""

from __future__ import annotations

from dataclasses import dataclass

#: The four type names, in the fixed order the reports print them.
KINDS = ("integer", "decimal", "boolean", "string")

INTEGER = "integer"
DECIMAL = "decimal"
BOOLEAN = "boolean"
STRING = "string"

_DIGITS = "0123456789"


@dataclass(frozen=True)
class Value:
    """One configuration value: its kind and the text that was written."""

    kind: str
    text: str


def _is_digits(text: str) -> bool:
    return text != "" and all(char in _DIGITS for char in text)


def _unsigned_part(text: str) -> str:
    """Removes one leading ``+`` or ``-``; ``""`` when nothing is left."""
    if text[:1] in ("+", "-"):
        return text[1:]
    return text


def _is_unsigned_integer(text: str) -> bool:
    """``0`` or ``[1-9][0-9]*`` — no leading zeros, so ``007`` is not a number."""
    if text == "0":
        return True
    return text[:1] in tuple("123456789") and _is_digits(text)


def is_integer_literal(text: str) -> bool:
    """Whether *text* is an integer literal: ``-?`` then ``0`` or ``[1-9][0-9]*``."""
    return _is_unsigned_integer(_unsigned_part(text))


def is_decimal_literal(text: str) -> bool:
    """Whether *text* is a decimal literal: an integer part, ``.``, digits.

    A decimal needs digits on both sides of the point and never an exponent, so
    ``1.5`` and ``-0.25`` are decimals while ``.5``, ``1.`` and ``1e3`` are
    strings.
    """
    unsigned = _unsigned_part(text)
    point = unsigned.find(".")
    if point == -1:
        return False
    return _is_unsigned_integer(unsigned[:point]) and _is_digits(unsigned[point + 1 :])


def infer(text: str) -> Value:
    """Types a bare value and wraps it, or returns it as a string."""
    if text == "true" or text == "false":
        return Value(BOOLEAN, text)
    if is_integer_literal(text):
        return Value(INTEGER, text)
    if is_decimal_literal(text):
        return Value(DECIMAL, text)
    return Value(STRING, text)


def string(text: str) -> Value:
    """Wraps quoted text, which is always a string whatever it looks like."""
    return Value(STRING, text)
