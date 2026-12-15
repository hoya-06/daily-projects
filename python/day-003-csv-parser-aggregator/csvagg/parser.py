"""An RFC 4180 CSV reader, written as an explicit state machine.

The grammar this file implements — and the Java and C versions implement the
same one, character for character — is:

* A **record** ends at ``\\r\\n``, at a bare ``\\r``, or at ``\\n``. The last
  record may end at the end of the file instead.
* A **field** is either *unquoted* (no quote, no delimiter, no record
  terminator) or *quoted*: it starts with ``"`` and runs to the matching
  closing quote, in which ``""`` stands for one literal quote. A delimiter, a
  record terminator and a quote are ordinary characters inside the quotes.
* After a closing quote only a delimiter, a record terminator or the end of
  the file may follow.
* A quote inside an unquoted field is an error, not a literal character: a
  field that contains a quote has to be quoted, and guessing what the writer
  meant is how CSV readers lose data.
* The file ends with a record terminator or not; a final terminator does not
  open an extra empty record. A blank line in the middle does produce a record
  with one empty field, which is what RFC 4180 says it is.

Every error carries the line and the column where parsing stopped, both
counted from 1, the column in Unicode code points.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Tuple

from .errors import CsvError, at

#: Characters that end a record. ``\r\n`` is one terminator, not two.
TERMINATORS = "\r\n"


@dataclass(frozen=True)
class Table:
    """A parsed document: the header record and the records under it.

    Both are tuples of strings, so a table can be shared and compared; the
    parser never hands out a structure it might still change.
    """

    header: Tuple[str, ...]
    rows: Tuple[Tuple[str, ...], ...]

    @property
    def width(self) -> int:
        """How many columns the header declares."""
        return len(self.header)


class _Parser:
    """Cursor over the text, with the bookkeeping the error messages need."""

    def __init__(self, text: str, delimiter: str) -> None:
        self._text = text
        self._delimiter = delimiter
        self._length = len(text)
        self._index = 0
        self.line = 1
        self.column = 1

    def has_more(self) -> bool:
        """True while a record is still waiting to be read."""
        return self._index < self._length

    def _take_unit(self) -> str:
        """Consumes one character, or a ``\\r\\n`` pair as a single line break.

        Returns the text it consumed, which is what a quoted field keeps.
        """
        text = self._text
        if text[self._index] == "\r" and self._index + 1 < self._length:
            if text[self._index + 1] == "\n":
                self._index += 2
                self.line += 1
                self.column = 1
                return "\r\n"
        char = text[self._index]
        self._index += 1
        if char in TERMINATORS:
            self.line += 1
            self.column = 1
        else:
            self.column += 1
        return char

    def parse_record(self) -> List[str]:
        """Reads one record and leaves the cursor after its terminator."""
        fields: List[str] = []
        while True:
            fields.append(self._parse_field())
            if self._index >= self._length:
                return fields
            char = self._text[self._index]
            self._take_unit()
            if char != self._delimiter:
                return fields

    def _parse_field(self) -> str:
        if self._index < self._length and self._text[self._index] == '"':
            return self._parse_quoted_field()
        return self._parse_unquoted_field()

    def _parse_unquoted_field(self) -> str:
        start = self._index
        while self._index < self._length:
            char = self._text[self._index]
            if char == self._delimiter or char in TERMINATORS:
                break
            if char == '"':
                raise at(self.line, self.column, "quote in unquoted field.")
            self._index += 1
            self.column += 1
        return self._text[start : self._index]

    def _parse_quoted_field(self) -> str:
        open_line, open_column = self.line, self.column
        self._index += 1
        self.column += 1
        parts: List[str] = []
        while True:
            if self._index >= self._length:
                raise at(open_line, open_column, "unterminated quoted field.")
            char = self._text[self._index]
            if char != '"':
                parts.append(self._take_unit())
                continue
            self._index += 1
            self.column += 1
            if self._index < self._length and self._text[self._index] == '"':
                self._index += 1
                self.column += 1
                parts.append('"')
                continue
            if self._index < self._length:
                following = self._text[self._index]
                if following != self._delimiter and following not in TERMINATORS:
                    raise at(
                        self.line,
                        self.column,
                        "unexpected character after closing quote.",
                    )
            return "".join(parts)


def parse_csv(text: str, delimiter: str = ",") -> Table:
    """Parses ``text`` into a :class:`Table`, or raises :class:`CsvError`.

    ``delimiter`` is a single character that the command line has already
    validated. The first record is the header; it has to name every column
    once, with a name that is not empty, because the report and the JSON are
    keyed by those names and neither could tell two columns apart.

    A leading byte-order mark is dropped: Excel writes one, and a header called
    ``\\ufeffid`` would be a column nobody can name.
    """
    if text.startswith("\ufeff"):
        text = text[1:]
    if not text:
        raise CsvError("input is empty: no header row.")

    parser = _Parser(text, delimiter)
    header = tuple(parser.parse_record())
    _validate_header(header)

    rows: List[Tuple[str, ...]] = []
    while parser.has_more():
        line = parser.line
        record = tuple(parser.parse_record())
        if len(record) != len(header):
            raise CsvError(_field_count_message(line, len(record), len(header)))
        rows.append(record)

    return Table(header=header, rows=tuple(rows))


def _validate_header(header: Tuple[str, ...]) -> None:
    """Rejects an empty or repeated column name, naming the columns involved."""
    seen = {}
    for position, name in enumerate(header, start=1):
        if not name:
            raise CsvError(f"empty column name in header (column {position}).")
        if name in seen:
            raise CsvError(
                f"duplicate column name '{name}' (columns {seen[name]} and {position})."
            )
        seen[name] = position


def _field_count_message(line: int, actual: int, expected: int) -> str:
    """Wording for a record whose width differs from the header's."""
    noun = "field" if actual == 1 else "fields"
    return f"line {line}: this record has {actual} {noun}, but the header has {expected}."
