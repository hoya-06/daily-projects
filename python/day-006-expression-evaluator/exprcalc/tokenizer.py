"""Turning expression text into tokens.

The tokenizer works on Unicode code points so that every position it reports
is a *line N, column M* pair counted in code points — the position a text
editor would show, also for expressions that contain Korean labels or emoji
in an error message.

Rules:

* blank characters are space and tab only;
* a line break — ``\\r\\n``, a bare ``\\r`` or ``\\n`` — is one separator
  token and starts a new line;
* a number is a run of ASCII digits, optionally followed by a point and at
  least one more digit, with at most :data:`FRACTION_DIGITS` fraction digits;
* an identifier starts with an ASCII letter or ``_`` and continues with ASCII
  letters, digits or ``_``;
* the operators are ``+ - * / % ^ ( ) = ;`` and the line break;
* a ``#`` starts a comment that runs to the end of the line and is ignored;
* anything else is an error at its own position.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional

from .errors import ExpressionError
from .numbers import FRACTION_DIGITS, MAX_MAGNITUDE, MAX_UNITS, SCALE


class Kind:
    """Token kinds, named as constants so error messages can switch on them."""

    NUMBER = "NUMBER"
    IDENT = "IDENT"
    PLUS = "PLUS"
    MINUS = "MINUS"
    STAR = "STAR"
    SLASH = "SLASH"
    PERCENT = "PERCENT"
    CARET = "CARET"
    LPAREN = "LPAREN"
    RPAREN = "RPAREN"
    EQUALS = "EQUALS"
    SEP = "SEP"
    EOF = "EOF"


_SINGLE: dict = {
    "+": Kind.PLUS,
    "-": Kind.MINUS,
    "*": Kind.STAR,
    "/": Kind.SLASH,
    "%": Kind.PERCENT,
    "^": Kind.CARET,
    "(": Kind.LPAREN,
    ")": Kind.RPAREN,
    "=": Kind.EQUALS,
    ";": Kind.SEP,
}


@dataclass(frozen=True)
class Token:
    """One lexical unit and where it starts."""

    kind: str
    text: str
    line: int
    column: int
    units: int = 0


def describe(token: Token) -> str:
    """How a token is named in an error message."""
    if token.kind == Kind.EOF:
        return "end of input"
    if token.kind == Kind.SEP:
        return "end of statement"
    if token.kind == Kind.NUMBER:
        return f"number '{token.text}'"
    if token.kind == Kind.IDENT:
        return f"identifier '{token.text}'"
    return f"'{token.text}'"


def is_ascii_digit(char: str) -> bool:
    """True for the ten ASCII digits only — not Arabic-Indic or fullwidth ones."""
    return "0" <= char <= "9"


def is_ident_start(char: str) -> bool:
    """True for an ASCII letter or underscore."""
    return ("a" <= char <= "z") or ("A" <= char <= "Z") or char == "_"


def is_ident_part(char: str) -> bool:
    """True for an ASCII letter, digit or underscore."""
    return is_ident_start(char) or is_ascii_digit(char)


class Tokenizer:
    """Scans text left to right, producing a token list ending in EOF."""

    def __init__(self, text: str) -> None:
        self.text = text
        self.pos = 0
        self.line = 1
        self.column = 1

    def _peek(self, offset: int = 0) -> Optional[str]:
        index = self.pos + offset
        if index < len(self.text):
            return self.text[index]
        return None

    def _advance_char(self) -> None:
        self.pos += 1
        self.column += 1

    def _consume_newline(self) -> None:
        if self._peek() == "\r" and self._peek(1) == "\n":
            self.pos += 2
        else:
            self.pos += 1
        self.line += 1
        self.column = 1

    def tokenize(self) -> List[Token]:
        """Scans the whole text and appends the EOF token."""
        tokens: List[Token] = []
        while self.pos < len(self.text):
            char = self.text[self.pos]

            if char == "#":
                while self.pos < len(self.text) and self.text[self.pos] not in "\r\n":
                    self._advance_char()
                continue

            if char == " " or char == "\t":
                self._advance_char()
                continue

            if char == "\r" or char == "\n":
                tokens.append(Token(Kind.SEP, char, self.line, self.column))
                self._consume_newline()
                continue

            if is_ascii_digit(char):
                tokens.append(self._number())
                continue

            if is_ident_start(char):
                tokens.append(self._identifier())
                continue

            kind = _SINGLE.get(char)
            if kind is not None:
                tokens.append(Token(kind, char, self.line, self.column))
                self._advance_char()
                continue

            raise self._unexpected_character(char)

        tokens.append(Token(Kind.EOF, "", self.line, self.column))
        return tokens

    def _unexpected_character(self, char: str) -> ExpressionError:
        code = ord(char)
        if code < 0x20 or code == 0x7F:
            return ExpressionError(
                self.line, self.column, f"unexpected control character U+{code:04X}."
            )
        return ExpressionError(
            self.line, self.column, f"unexpected character '{char}'."
        )

    def _number(self) -> Token:
        start_line, start_column = self.line, self.column
        start = self.pos
        whole = 0
        while self.pos < len(self.text) and is_ascii_digit(self.text[self.pos]):
            digit = ord(self.text[self.pos]) - ord("0")
            if whole > (MAX_MAGNITUDE - digit) // 10:
                raise ExpressionError(start_line, start_column, "number is too large.")
            whole = whole * 10 + digit
            self._advance_char()

        fraction = 0
        fraction_digits = 0
        if self._peek() == ".":
            dot_line, dot_column = self.line, self.column
            self._advance_char()
            if self._peek() is None or not is_ascii_digit(self._peek() or ""):
                raise ExpressionError(
                    dot_line, dot_column, "expected a digit after the decimal point."
                )
            while self.pos < len(self.text) and is_ascii_digit(self.text[self.pos]):
                if fraction_digits == FRACTION_DIGITS:
                    raise ExpressionError(
                        self.line, self.column, "too many fraction digits (limit 6)."
                    )
                fraction = fraction * 10 + (ord(self.text[self.pos]) - ord("0"))
                fraction_digits += 1
                self._advance_char()

        if fraction_digits < FRACTION_DIGITS:
            fraction *= 10 ** (FRACTION_DIGITS - fraction_digits)

        units = whole * SCALE + fraction
        if units > MAX_UNITS:
            raise ExpressionError(start_line, start_column, "number is too large.")
        return Token(Kind.NUMBER, self.text[start : self.pos], start_line, start_column, units)

    def _identifier(self) -> Token:
        start_line, start_column = self.line, self.column
        start = self.pos
        while self.pos < len(self.text) and is_ident_part(self.text[self.pos]):
            self._advance_char()
        return Token(
            Kind.IDENT, self.text[start : self.pos], start_line, start_column
        )


def tokenize(text: str) -> List[Token]:
    """Tokenizes *text*, raising :class:`ExpressionError` on a bad character."""
    return Tokenizer(text).tokenize()
