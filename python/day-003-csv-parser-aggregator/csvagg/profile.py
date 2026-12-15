"""Turning a parsed table into one profile per column.

A profile answers four questions about a column: what kind of value it holds,
how many values it has, how many are empty, and how many distinct values there
are. With ``--stats`` it also answers the numeric ones — minimum, maximum, sum
and mean — and it answers them exactly, because the values are scaled integers.

The type of a column is inferred from all of its non-empty values at once:

* ``integer`` — every value is an integer within the range of the day;
* ``decimal`` — every value is a number (an integer or a decimal), but not all
  of them are integers;
* ``text`` — at least one value is not a number;
* ``empty`` — there is no value at all.

Inference is all-or-nothing on purpose. A column of numbers with one ``n/a``
in it is text: the report can then say "text, 199 values, 1 empty, 42
distinct" without pretending that the one unreadable cell was a number.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence, Tuple

from .errors import CsvError
from .numbers import (
    INT64_MAX,
    INT64_MIN,
    format_hundredths,
    format_value,
    mean_hundredths,
    parse_decimal,
    parse_integer,
)
from .parser import Table

KIND_INTEGER = "integer"
KIND_DECIMAL = "decimal"
KIND_TEXT = "text"
KIND_EMPTY = "empty"


@dataclass(frozen=True)
class ColumnProfile:
    """What one column of the document contains.

    ``minimum``, ``maximum`` and ``total`` are stored in the column's own
    units — plain integers for an integer column, units of 1e-6 for a decimal
    one — and are None for a text or empty column.
    """

    name: str
    kind: str
    count: int
    empty: int
    distinct: int
    minimum: Optional[int] = None
    maximum: Optional[int] = None
    total: Optional[int] = None
    mean_hundredths: Optional[int] = None

    @property
    def is_numeric(self) -> bool:
        """True for the two kinds that carry aggregates."""
        return self.kind in (KIND_INTEGER, KIND_DECIMAL)

    def render_minimum(self) -> str:
        return format_value(self._required(self.minimum), self.kind == KIND_DECIMAL)

    def render_maximum(self) -> str:
        return format_value(self._required(self.maximum), self.kind == KIND_DECIMAL)

    def render_total(self) -> str:
        return format_value(self._required(self.total), self.kind == KIND_DECIMAL)

    def render_mean(self) -> str:
        return format_hundredths(self._required(self.mean_hundredths))

    @staticmethod
    def _required(value: Optional[int]) -> int:
        if value is None:  # pragma: no cover - guarded by is_numeric
            raise ValueError("column has no numeric aggregate")
        return value


@dataclass(frozen=True)
class TableProfile:
    """Every column of one document, with the source it came from."""

    source: str
    delimiter: str
    rows: int
    include_stats: bool
    columns: Tuple[ColumnProfile, ...]


def profile_table(
    table: Table, source: str, delimiter: str, include_stats: bool
) -> TableProfile:
    """Profiles every column of ``table``, in header order."""
    columns = tuple(
        _profile_column(name, [row[index] for row in table.rows])
        for index, name in enumerate(table.header)
    )
    return TableProfile(
        source=source,
        delimiter=delimiter,
        rows=len(table.rows),
        include_stats=include_stats,
        columns=columns,
    )


def _profile_column(name: str, values: Sequence[str]) -> ColumnProfile:
    """Infers the type of one column and computes its aggregates."""
    non_empty = [value for value in values if value]
    empty = len(values) - len(non_empty)

    if not non_empty:
        return ColumnProfile(name=name, kind=KIND_EMPTY, count=0, empty=empty, distinct=0)

    as_integers = [parse_integer(value) for value in non_empty]
    if all(value is not None for value in as_integers):
        numbers: List[int] = [value for value in as_integers if value is not None]
        kind = KIND_INTEGER
    else:
        as_decimals = [parse_decimal(value) for value in non_empty]
        if not all(value is not None for value in as_decimals):
            return ColumnProfile(
                name=name,
                kind=KIND_TEXT,
                count=len(non_empty),
                empty=empty,
                distinct=len(set(non_empty)),
            )
        numbers = [value for value in as_decimals if value is not None]
        kind = KIND_DECIMAL

    total = 0
    minimum = numbers[0]
    maximum = numbers[0]
    for number in numbers:
        total = _add(total, number, name)
        if number < minimum:
            minimum = number
        if number > maximum:
            maximum = number

    return ColumnProfile(
        name=name,
        kind=kind,
        count=len(numbers),
        empty=empty,
        distinct=len(set(numbers)),
        minimum=minimum,
        maximum=maximum,
        total=total,
        mean_hundredths=mean_hundredths(total, len(numbers), kind == KIND_DECIMAL),
    )


def _add(total: int, value: int, name: str) -> int:
    """Adds one value, refusing to wrap around a 64-bit integer.

    An overflowing sum is a fact about the document, not a bug in the reader,
    so it is reported with the column that caused it instead of a wrong number.
    """
    if (value > 0 and total > INT64_MAX - value) or (
        value < 0 and total < INT64_MIN - value
    ):
        raise CsvError(f"column '{name}': the sum does not fit in a 64-bit integer.")
    return total + value
