"""A strict line-by-line parser for the INI dialect of Day 005.

One file is parsed into a :class:`Document`: the assignments it makes, in the
order they were written, each carrying the section it lands in. Nothing is
merged and nothing is overridden here — that is :mod:`iniconf.config`'s job —
but everything that one file must get right is decided here:

* lines are split on ``\\r\\n``, bare ``\\r`` or ``\\n``, and a position is
  reported as ``line N, column M`` counting code points;
* blank lines and whole-line comments (``#`` or ``;`` as the first non-blank
  character) are ignored, and a comment is never stripped from the end of
  another line, so a ``#`` inside a value is part of that value;
* a key before the first section header belongs to the global section, whose
  name is the empty string;
* sections and keys must not be defined twice in one file;
* a quoted value is a string and may be followed only by blanks.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Dict, List, Optional, Set, Tuple

from .errors import IniError, at
from .values import Value, infer, string

#: The blank characters a line may be indented with.
BLANKS = " \t"

#: Characters that start a whole-line comment.
COMMENT_STARTS = "#;"

_HEX_DIGITS = "0123456789abcdefABCDEF"

_SIMPLE_ESCAPES = {
    "\\": "\\",
    '"': '"',
    "'": "'",
    "n": "\n",
    "r": "\r",
    "t": "\t",
    "0": "\0",
}


@dataclass(frozen=True)
class Assignment:
    """One ``key = value`` line: where it was, and what it sets."""

    section: str
    key: str
    value: Value
    line: int
    column: int


@dataclass
class Document:
    """One parsed file: its display name and its assignments in file order."""

    source: str
    assignments: List[Assignment] = field(default_factory=list)


def split_lines(text: str) -> List[str]:
    """Splits *text* into lines on ``\\r\\n``, bare ``\\r`` or ``\\n``.

    The terminators are not part of the lines and a final terminator does not
    start an empty last line, so ``"a\\n"`` has one line and ``"a"`` has one
    line too.
    """
    lines: List[str] = []
    start = 0
    index = 0
    length = len(text)

    while index < length:
        char = text[index]
        if char == "\r":
            lines.append(text[start:index])
            index += 1
            if index < length and text[index] == "\n":
                index += 1
            start = index
        elif char == "\n":
            lines.append(text[start:index])
            index += 1
            start = index
        else:
            index += 1

    if start < length:
        lines.append(text[start:])
    return lines


def char_label(char: str) -> str:
    """How a character is shown inside an error message."""
    code = ord(char)
    if code < 0x20 or code == 0x7F:
        return f"U+{code:04X}"
    return f"'{char}'"


def _is_control(char: str) -> bool:
    code = ord(char)
    return code < 0x20 or code == 0x7F


class _LineParser:
    """The rules for one line, with the position needed to report an error."""

    def __init__(self, source: str, number: int, line: str) -> None:
        self.source = source
        self.number = number
        self.line = line

    def fail(self, index: int, message: str) -> IniError:
        """An error at 0-based *index* of this line, reported 1-based."""
        return at(self.source, self.number, index + 1, message)

    def skip_blanks(self, index: int) -> int:
        while index < len(self.line) and self.line[index] in BLANKS:
            index += 1
        return index

    def check_section_name(self, raw: str, offset: int) -> None:
        """Rejects control characters in a section name, naming its column."""
        for step, char in enumerate(raw):
            if _is_control(char):
                raise self.fail(
                    offset + step,
                    f"invalid control character {char_label(char)} in a section name.",
                )

    def parse_section(self, start: int) -> str:
        """Parses ``[name]``; returns the section name."""
        close = self.line.find("]", start + 1)
        if close == -1:
            raise self.fail(start, "section header is missing its closing ']'.")

        raw = self.line[start + 1 : close]
        self.check_section_name(raw, start + 1)
        name = raw.strip(BLANKS)
        if name == "":
            raise self.fail(start, "section header has an empty name.")

        after = self.skip_blanks(close + 1)
        if after < len(self.line):
            raise self.fail(after, "unexpected text after a section header.")
        return name

    def parse_string(self, start: int) -> Tuple[str, int]:
        """Parses a quoted value starting at *start*; returns (text, end index).

        A double-quoted value honours backslash escapes; a single-quoted one is
        literal, which is the place to put a Windows path or an apostrophe-free
        text without escaping anything.
        """
        quote = self.line[start]
        pieces: List[str] = []
        index = start + 1
        length = len(self.line)

        while index < length:
            char = self.line[index]

            if quote == "'":
                if char == "'":
                    index += 1
                    self.check_after_quote(index)
                    return "".join(pieces), index
                if _is_control(char):
                    raise self.fail(
                        index,
                        f"invalid control character {char_label(char)} inside a string.",
                    )
                pieces.append(char)
                index += 1
                continue

            if char == '"':
                index += 1
                self.check_after_quote(index)
                return "".join(pieces), index
            if char == "\\":
                text, index = self.parse_escape(index, pieces)
                pieces.extend(text)
                continue
            if _is_control(char):
                raise self.fail(
                    index,
                    f"invalid control character {char_label(char)} inside a string.",
                )
            pieces.append(char)
            index += 1

        raise self.fail(start, "unterminated string.")

    def check_after_quote(self, index: int) -> None:
        """Nothing but blanks may follow the closing quote."""
        after = self.skip_blanks(index)
        if after < len(self.line):
            raise self.fail(after, "unexpected text after a closing quote.")

    def parse_escape(self, index: int, pieces: List[str]) -> Tuple[List[str], int]:
        """Parses one ``\\...`` escape at *index*; returns (pieces, next index)."""
        length = len(self.line)
        if index + 1 >= length:
            raise self.fail(index, "unterminated string.")

        kind = self.line[index + 1]
        if kind in _SIMPLE_ESCAPES:
            return [_SIMPLE_ESCAPES[kind]], index + 2
        if kind != "u":
            raise self.fail(index, f"unknown escape '\\{kind}'.")

        high = self.read_hex(index, index + 2)
        if 0xD800 <= high <= 0xDBFF:
            if self.line[index + 6 : index + 8] != "\\u":
                raise self.fail(
                    index,
                    "a high surrogate escape must be followed by a low surrogate escape.",
                )
            low = self.read_hex(index, index + 8)
            if not 0xDC00 <= low <= 0xDFFF:
                raise self.fail(
                    index,
                    "a high surrogate escape must be followed by a low surrogate escape.",
                )
            code_point = 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00)
            return [chr(code_point)], index + 12
        if 0xDC00 <= high <= 0xDFFF:
            raise self.fail(
                index, "a low surrogate escape must follow a high surrogate escape."
            )
        return [chr(high)], index + 6

    def read_hex(self, start: int, index: int) -> int:
        """Reads the four hex digits of ``\\uXXXX`` whose ``u`` ends at *index*."""
        digits = self.line[index : index + 4]
        if len(digits) < 4 or any(char not in _HEX_DIGITS for char in digits):
            raise self.fail(
                start, "an escape needs four hexadecimal digits: '\\uXXXX'."
            )
        return int(digits, 16)

    def parse_value(self, start: int) -> Value:
        """Parses the value part of a key/value line, blanks already skipped."""
        if start >= len(self.line):
            return string("")

        first = self.line[start]
        if first == '"' or first == "'":
            text, _ = self.parse_string(start)
            return string(text)

        end = len(self.line)
        while end > start and self.line[end - 1] in BLANKS:
            end -= 1
        for index in range(start, end):
            char = self.line[index]
            if _is_control(char) and char != "\t":
                raise self.fail(
                    index,
                    f"invalid control character {char_label(char)} inside a value.",
                )
        return infer(self.line[start:end])

    def parse_pair(self, start: int) -> Tuple[str, Value]:
        """Parses ``key = value`` starting at *start*; returns (key, value)."""
        equals = self.line.find("=", start)
        if equals == -1:
            raise self.fail(start, "a key/value line needs an '='.")

        key_end = equals
        while key_end > start and self.line[key_end - 1] in BLANKS:
            key_end -= 1
        key = self.line[start:key_end]
        if key == "":
            raise self.fail(equals, "missing key before '='.")

        for index in range(start, key_end):
            char = self.line[index]
            if char in BLANKS:
                raise self.fail(index, "whitespace is not allowed inside a key.")
            if char in "[].":
                raise self.fail(index, f"a key must not contain {char_label(char)}.")
            if _is_control(char):
                raise self.fail(
                    index, f"invalid control character {char_label(char)} in a key."
                )

        value = self.parse_value(self.skip_blanks(equals + 1))
        return key, value


def parse_document(text: str, source: str) -> Document:
    """Parses one decoded file into a :class:`Document`.

    Raises :class:`IniError` for the first line that breaks a rule, with the
    file name and the position on it.
    """
    document = Document(source=source)
    section = ""
    seen_sections: Set[str] = set()
    seen_keys: Set[Tuple[str, str]] = set()

    for number, line in enumerate(split_lines(text), start=1):
        parser = _LineParser(source, number, line)
        start = parser.skip_blanks(0)

        if start >= len(line) or line[start] in COMMENT_STARTS:
            continue

        if line[start] == "[":
            name = parser.parse_section(start)
            if name in seen_sections:
                raise parser.fail(start, f'section "{name}" is already defined.')
            seen_sections.add(name)
            section = name
            continue

        key, value = parser.parse_pair(start)
        if (section, key) in seen_keys:
            where = (
                "the global section" if section == "" else f'section "{section}"'
            )
            raise parser.fail(start, f'duplicate key "{key}" in {where}.')
        seen_keys.add((section, key))
        document.assignments.append(
            Assignment(
                section=section,
                key=key,
                value=value,
                line=number,
                column=start + 1,
            )
        )

    return document
