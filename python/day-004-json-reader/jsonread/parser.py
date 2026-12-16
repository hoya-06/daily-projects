"""A strict recursive-descent parser for RFC 8259 JSON.

The parser works on decoded text, one Unicode code point at a time, and tracks
the line and column of the cursor so every error can say where it stopped.
Recursion follows the grammar: a value is a container (which parses nested
values) or a scalar. The node model the recursion produces is in
:mod:`jsonread.model`.

Rules beyond the RFC's minimum, all documented in the README:

* the bytes must be valid UTF-8, and one leading U+FEFF byte-order mark is
  ignored;
* duplicate member names in one object are an error, because ``--path`` must
  have one value to return;
* a ``\\u`` surrogate escape must be a complete surrogate pair, so no lone
  surrogate can reach the output;
* nesting is limited to 256 levels so a malicious document cannot exhaust the
  call stack.
"""

from __future__ import annotations

from typing import List, Tuple

from .errors import JsonError, at
from .model import (
    ArrayNode,
    BooleanNode,
    Node,
    NullNode,
    NumberNode,
    ObjectNode,
    StringNode,
)

#: Maximum nesting of containers, root included.
MAX_DEPTH = 256

_WHITESPACE = " \t\r\n"
_HEX_DIGITS = "0123456789abcdefABCDEF"
_SIMPLE_ESCAPES = {
    '"': '"',
    "\\": "\\",
    "/": "/",
    "b": "\b",
    "f": "\f",
    "n": "\n",
    "r": "\r",
    "t": "\t",
}


def _is_digit(char: str) -> bool:
    return "0" <= char <= "9"


def _char_label(char: str) -> str:
    """How a character is shown inside an error message."""
    code = ord(char)
    if code < 0x20 or code == 0x7F:
        return f"U+{code:04X}"
    return f"'{char}'"


def _quote(text: str) -> str:
    """Quotes text as a JSON string, keeping non-ASCII readable."""
    out = ['"']
    for char in text:
        if char == '"':
            out.append('\\"')
        elif char == "\\":
            out.append("\\\\")
        elif char == "\n":
            out.append("\\n")
        elif char == "\r":
            out.append("\\r")
        elif char == "\t":
            out.append("\\t")
        elif char == "\b":
            out.append("\\b")
        elif char == "\f":
            out.append("\\f")
        elif ord(char) < 0x20:
            out.append(f"\\u{ord(char):04x}")
        else:
            out.append(char)
    out.append('"')
    return "".join(out)


def parse_json(text: str) -> Node:
    """Parses a complete JSON document and returns its root node.

    A single leading U+FEFF is ignored. Raises :class:`JsonError` for any
    document that does not follow the grammar.
    """
    if text.startswith("\ufeff"):
        text = text[1:]
    return _Parser(text).parse()


class _Parser:
    """Cursor, position tracking and the recursive grammar."""

    def __init__(self, text: str) -> None:
        self.text = text
        self.length = len(text)
        self.pos = 0
        self.line = 1
        self.column = 1

    # -- cursor ---------------------------------------------------------

    def _at_end(self) -> bool:
        return self.pos >= self.length

    def _peek(self) -> str:
        return self.text[self.pos]

    def _advance(self) -> str:
        """Consumes one code point, counting ``\\r\\n`` as one line break."""
        char = self.text[self.pos]
        self.pos += 1
        if char == "\r":
            if self.pos < self.length and self.text[self.pos] == "\n":
                self.pos += 1
            self.line += 1
            self.column = 1
        elif char == "\n":
            self.line += 1
            self.column = 1
        else:
            self.column += 1
        return char

    def _skip_whitespace(self) -> None:
        while not self._at_end() and self._peek() in _WHITESPACE:
            self._advance()

    def _fail(self, message: str, line: int = 0, column: int = 0) -> JsonError:
        if line == 0:
            return at(self.line, self.column, message)
        return at(line, column, message)

    # -- grammar --------------------------------------------------------

    def parse(self) -> Node:
        self._skip_whitespace()
        if self._at_end():
            raise self._fail("unexpected end of input where a value was expected.")
        value = self._parse_value(1)
        self._skip_whitespace()
        if not self._at_end():
            raise self._fail(
                f"unexpected character {_char_label(self._peek())} after the root value."
            )
        return value

    def _parse_value(self, depth: int) -> Node:
        if self._at_end():
            raise self._fail("unexpected end of input where a value was expected.")
        char = self._peek()
        if char == "{":
            if depth > MAX_DEPTH:
                raise self._fail(f"nesting is too deep (limit {MAX_DEPTH}).")
            return self._parse_object(depth)
        if char == "[":
            if depth > MAX_DEPTH:
                raise self._fail(f"nesting is too deep (limit {MAX_DEPTH}).")
            return self._parse_array(depth)
        if char == '"':
            return StringNode(self._parse_string())
        if char == "-" or _is_digit(char):
            return NumberNode(self._parse_number())
        if char == "t":
            self._parse_literal("true")
            return BooleanNode(True)
        if char == "f":
            self._parse_literal("false")
            return BooleanNode(False)
        if char == "n":
            self._parse_literal("null")
            return NullNode()
        if char == ".":
            raise self._fail("invalid number: a number cannot start with '.'.")
        if char == "+":
            raise self._fail("invalid number: a leading '+' is not allowed.")
        raise self._fail(f"expected a value, found {_char_label(char)}.")

    def _parse_object(self, depth: int) -> ObjectNode:
        self._advance()  # {
        members: List[Tuple[str, Node]] = []
        seen = set()
        after_comma = False

        self._skip_whitespace()
        if self._at_end():
            raise self._fail("unexpected end of input in an object.")
        if self._peek() == "}":
            self._advance()
            return ObjectNode(())

        while True:
            if self._peek() != '"':
                if after_comma and self._peek() == "}":
                    raise self._fail("trailing comma in an object is not allowed.")
                if after_comma:
                    raise self._fail(
                        f"expected a member name in the object, found {_char_label(self._peek())}."
                    )
                raise self._fail(
                    "expected a member name or '}' in the object, "
                    f"found {_char_label(self._peek())}."
                )

            key_line, key_column = self.line, self.column
            key = self._parse_string()
            if key in seen:
                raise self._fail(
                    f"duplicate key {_quote(key)} in the object.", key_line, key_column
                )
            seen.add(key)

            self._skip_whitespace()
            if self._at_end():
                raise self._fail("unexpected end of input, expected ':'.")
            if self._peek() != ":":
                raise self._fail(f"expected ':', found {_char_label(self._peek())}.")
            self._advance()

            self._skip_whitespace()
            value = self._parse_value(depth + 1)
            members.append((key, value))

            self._skip_whitespace()
            if self._at_end():
                raise self._fail("unexpected end of input, expected ',' or '}'.")
            char = self._peek()
            if char == ",":
                self._advance()
                self._skip_whitespace()
                if self._at_end():
                    raise self._fail("unexpected end of input in an object.")
                after_comma = True
                continue
            if char == "}":
                self._advance()
                return ObjectNode(tuple(members))
            raise self._fail(
                f"expected ',' or '}}', found {_char_label(char)}."
            )

    def _parse_array(self, depth: int) -> ArrayNode:
        self._advance()  # [
        elements: List[Node] = []
        after_comma = False

        self._skip_whitespace()
        if self._at_end():
            raise self._fail("unexpected end of input in an array.")
        if self._peek() == "]":
            self._advance()
            return ArrayNode(())

        while True:
            if after_comma and self._peek() == "]":
                raise self._fail("trailing comma in an array is not allowed.")
            elements.append(self._parse_value(depth + 1))

            self._skip_whitespace()
            if self._at_end():
                raise self._fail("unexpected end of input, expected ',' or ']'.")
            char = self._peek()
            if char == ",":
                self._advance()
                self._skip_whitespace()
                if self._at_end():
                    raise self._fail("unexpected end of input in an array.")
                after_comma = True
                continue
            if char == "]":
                self._advance()
                return ArrayNode(tuple(elements))
            raise self._fail(f"expected ',' or ']', found {_char_label(char)}.")

    def _parse_string(self) -> str:
        self._advance()  # opening quote
        out: List[str] = []

        while True:
            if self._at_end():
                raise self._fail("unterminated string.")
            char = self._peek()
            if char == '"':
                self._advance()
                return "".join(out)
            if char == "\\":
                escape_line, escape_column = self.line, self.column
                self._advance()
                if self._at_end():
                    raise self._fail("unterminated string.")
                escape = self._peek()
                simple = _SIMPLE_ESCAPES.get(escape)
                if simple is not None:
                    out.append(simple)
                    self._advance()
                elif escape == "u":
                    self._advance()
                    code = self._read_hex4(escape_line, escape_column)
                    out.append(self._decode_unicode_escape(code, escape_line, escape_column))
                else:
                    if ord(escape) < 0x20 or ord(escape) == 0x7F:
                        raise self._fail(
                            f"invalid escape sequence: backslash followed by U+{ord(escape):04X}.",
                            escape_line,
                            escape_column,
                        )
                    raise self._fail(
                        f"invalid escape sequence '\\{escape}'.",
                        escape_line,
                        escape_column,
                    )
            else:
                code = ord(char)
                if code < 0x20:
                    raise self._fail(
                        f"control character U+{code:04X} must be escaped in a string."
                    )
                out.append(char)
                self._advance()

    def _read_hex4(self, escape_line: int, escape_column: int) -> int:
        """Reads exactly four hex digits after ``\\u`` or fails at the backslash."""
        value = 0
        for _ in range(4):
            if self._at_end() or self._peek() not in _HEX_DIGITS:
                raise self._fail(
                    "invalid Unicode escape sequence.", escape_line, escape_column
                )
            value = value * 16 + int(self._advance(), 16)
        return value

    def _decode_unicode_escape(self, code: int, line: int, column: int) -> str:
        """Turns a 16-bit ``\\u`` value into text, joining surrogate pairs."""
        if 0xD800 <= code <= 0xDBFF:
            if not (
                self.pos + 1 < self.length
                and self.text[self.pos] == "\\"
                and self.text[self.pos + 1] == "u"
            ):
                raise self._fail(
                    "unpaired high surrogate in Unicode escape sequence.", line, column
                )
            low_line, low_column = self.line, self.column
            self._advance()  # backslash
            self._advance()  # u
            low = self._read_hex4(low_line, low_column)
            if not 0xDC00 <= low <= 0xDFFF:
                raise self._fail(
                    "unpaired high surrogate in Unicode escape sequence.", line, column
                )
            return chr(0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00))
        if 0xDC00 <= code <= 0xDFFF:
            raise self._fail(
                "unpaired low surrogate in Unicode escape sequence.", line, column
            )
        return chr(code)

    def _parse_number(self) -> str:
        start = self.pos

        if self._peek() == "-":
            self._advance()
            if self._at_end() or not _is_digit(self._peek()):
                raise self._fail("invalid number: expected a digit after '-'.")
        if self._at_end() or not _is_digit(self._peek()):
            raise self._fail("invalid number: expected a digit.")

        if self._peek() == "0":
            self._advance()
            if not self._at_end() and _is_digit(self._peek()):
                raise self._fail("invalid number: leading zeros are not allowed.")
        else:
            while not self._at_end() and _is_digit(self._peek()):
                self._advance()

        if not self._at_end() and self._peek() == ".":
            self._advance()
            if self._at_end() or not _is_digit(self._peek()):
                raise self._fail("invalid number: expected a digit after the decimal point.")
            while not self._at_end() and _is_digit(self._peek()):
                self._advance()

        if not self._at_end() and self._peek() in "eE":
            self._advance()
            if not self._at_end() and self._peek() in "+-":
                self._advance()
            if self._at_end() or not _is_digit(self._peek()):
                raise self._fail("invalid number: expected a digit in the exponent.")
            while not self._at_end() and _is_digit(self._peek()):
                self._advance()

        return self.text[start : self.pos]

    def _parse_literal(self, word: str) -> None:
        start_line, start_column = self.line, self.column
        for expected in word:
            if self._at_end() or self._peek() != expected:
                raise self._fail(
                    f"invalid literal: expected '{word}'.", start_line, start_column
                )
            self._advance()
