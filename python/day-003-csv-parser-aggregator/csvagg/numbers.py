"""Exact numbers: reading them, and printing them back.

CSV numbers are held as scaled integers rather than binary floating point.
That is what makes the three implementations of Day 003 print identical
digits: ``0.1 + 0.2`` is ``0.30000000000000004`` as a float and ``0.3`` as a
scaled integer, and only one of those belongs in a report.

A value is accepted when it is an integer, or a decimal with at most six
fraction digits, with a magnitude of at most :data:`MAX_MAGNITUDE`. Anything
else — exponents, thousands separators, surrounding spaces, ``1,5`` — is not a
number for this program, and a column containing one becomes text.
"""

from __future__ import annotations

from typing import Optional

#: Fraction digits kept for a decimal value: one unit is 1e-6.
SCALE = 1_000_000

#: Fraction digits a written decimal may have.
FRACTION_DIGITS = 6

#: Largest magnitude a numeric value may have.
MAX_MAGNITUDE = 10**12

#: Largest magnitude a scaled value may have, in units of 1e-6.
MAX_UNITS = MAX_MAGNITUDE * SCALE

INT64_MAX = 2**63 - 1
INT64_MIN = -(2**63)


def is_ascii_digits(text: str) -> bool:
    """True when ``text`` is a non-empty run of the ten ASCII digits.

    ``str.isdecimal`` would also accept Arabic-Indic and fullwidth digits, which
    Java and C would read differently, so the range is spelled out.
    """
    if not text:
        return False
    return all("0" <= char <= "9" for char in text)


def parse_integer(text: str) -> Optional[int]:
    """Returns the value of ``text`` as an integer, or None if it is not one."""
    body = text[1:] if text[:1] in "+-" else text
    if not is_ascii_digits(body):
        return None
    value = int(body) * (-1 if text[:1] == "-" else 1)
    if value > MAX_MAGNITUDE or value < -MAX_MAGNITUDE:
        return None
    return value


def parse_decimal(text: str) -> Optional[int]:
    """Returns the scaled value of ``text`` in units of 1e-6, or None.

    Accepted shapes: ``12``, ``-3.5``, ``+0.125``, ``.5``. A trailing point
    (``1.``) and an exponent (``1e3``) are rejected — the first is a typo more
    often than a number, the second cannot be held exactly.
    """
    body = text[1:] if text[:1] in "+-" else text
    sign = -1 if text[:1] == "-" else 1
    whole, point, fraction = body.partition(".")
    if not point:
        whole, fraction = body, ""
        if not is_ascii_digits(whole):
            return None
    else:
        if not is_ascii_digits(fraction) or len(fraction) > FRACTION_DIGITS:
            return None
        if whole and not is_ascii_digits(whole):
            return None
    digits = (whole or "0") + fraction.ljust(FRACTION_DIGITS, "0")
    units = int(digits) if digits else 0
    if units > MAX_UNITS:
        return None
    return units * sign


def format_value(units: int, is_decimal: bool) -> str:
    """Renders a stored value: plain digits for an integer column, a trimmed
    decimal for a decimal column (``41.5``, ``99``, ``-0.25``)."""
    if not is_decimal:
        return str(units)
    return format_scaled(units)


def format_scaled(units: int) -> str:
    """Renders a scaled value without trailing fraction zeros."""
    sign = "-" if units < 0 else ""
    whole, fraction = divmod(abs(units), SCALE)
    if fraction == 0:
        return f"{sign}{whole}"
    digits = f"{fraction:06d}".rstrip("0")
    return f"{sign}{whole}.{digits}"


def format_hundredths(hundredths: int) -> str:
    """Renders a mean as a fixed two-place decimal (``4.50``, ``-0.13``)."""
    sign = "-" if hundredths < 0 else ""
    whole, fraction = divmod(abs(hundredths), 100)
    return f"{sign}{whole}.{fraction:02d}"


def truncating_quotient(numerator: int, denominator: int) -> int:
    """Integer division that truncates toward zero, as C and Java do.

    ``//`` in Python floors, which would round a negative mean the other way.
    """
    quotient = abs(numerator) // denominator
    return quotient if numerator >= 0 else -quotient


def round_half_away(numerator: int, denominator: int) -> int:
    """``numerator / denominator`` rounded to the nearest integer, halves away
    from zero — the rounding a reader expects of a reported mean."""
    quotient = truncating_quotient(numerator, denominator)
    remainder = numerator - quotient * denominator
    if 2 * abs(remainder) >= denominator:
        quotient += 1 if numerator > 0 else -1
    return quotient


def mean_hundredths(total: int, count: int, is_decimal: bool) -> int:
    """The mean of ``count`` values, in hundredths, rounded half away from zero.

    For an integer column the mean is ``total / count``; for a decimal column
    it is ``total / count`` in units of 1e-6. Both are reduced to hundredths
    with integer arithmetic only, so no rounding error can creep in.
    """
    if is_decimal:
        return round_half_away(total, count * (SCALE // 100))
    whole = truncating_quotient(total, count)
    remainder = total - whole * count
    return whole * 100 + round_half_away(remainder * 100, count)
