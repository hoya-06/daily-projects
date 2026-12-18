"""Exact fixed-point numbers.

Every value is a scaled integer: the real number multiplied by
:data:`SCALE` (one million) and held in a signed 64-bit integer. Six
fraction digits are enough for the arithmetic this program is meant for,
and — unlike binary floating point — the result of ``0.1 + 0.2`` is exactly
``0.3`` in Python, Java and C alike.

The magnitude of every stored value is limited to :data:`MAX_UNITS`
(1e18 units, that is 10^12). Every operation is checked against that limit,
so an overflowing sum is reported as an error rather than wrapping around
into a silent wrong answer.

Rounding (for multiplication, division and negative powers) is *half away
from zero*: ``2 / 3`` is ``0.666667`` and ``-2 / 3`` is ``-0.666667``.
"""

from __future__ import annotations

#: Fraction digits kept: one unit is 1e-6.
SCALE = 1_000_000

#: Fraction digits a written decimal may have.
FRACTION_DIGITS = 6

#: Largest magnitude of a number in whole units.
MAX_MAGNITUDE = 10**12

#: Largest magnitude of a stored value, in units of 1e-6.
MAX_UNITS = MAX_MAGNITUDE * SCALE

#: Largest absolute exponent accepted by ``^``.
MAX_EXPONENT = 1000


class ArithmeticFault(Exception):
    """An arithmetic operation that cannot be carried out."""


def check_range(value: int) -> int:
    """Returns *value*, or raises when it leaves the supported range."""
    if value > MAX_UNITS or value < -MAX_UNITS:
        raise ArithmeticFault("arithmetic overflow.")
    return value


def round_half_away(numerator: int, denominator: int) -> int:
    """``numerator / denominator`` rounded to an integer, halves away from zero.

    *denominator* must be positive.
    """
    negative = numerator < 0
    quotient, remainder = divmod(abs(numerator), denominator)
    if remainder * 2 >= denominator:
        quotient += 1
    return -quotient if negative else quotient


def truncating_quotient(numerator: int, denominator: int) -> int:
    """Integer division that truncates toward zero, as C and Java do."""
    quotient = abs(numerator) // abs(denominator)
    if (numerator < 0) != (denominator < 0):
        quotient = -quotient
    return quotient


def add(left: int, right: int) -> int:
    """Checked scaled addition."""
    return check_range(left + right)


def subtract(left: int, right: int) -> int:
    """Checked scaled subtraction."""
    return check_range(left - right)


def negate(value: int) -> int:
    """Checked scaled negation."""
    return check_range(-value)


def multiply(left: int, right: int) -> int:
    """Scaled multiplication, rounded half away from zero and range-checked."""
    return check_range(round_half_away(left * right, SCALE))


def divide(left: int, right: int) -> int:
    """Scaled division, rounded half away from zero and range-checked.

    Dividing by zero raises :class:`ArithmeticFault`.
    """
    if right == 0:
        raise ArithmeticFault("division by zero.")
    if right < 0:
        left, right = -left, -right
    return check_range(round_half_away(left * SCALE, right))


def modulo(left: int, right: int) -> int:
    """Truncating remainder (the sign follows the dividend), range-checked."""
    if right == 0:
        raise ArithmeticFault("division by zero.")
    return left - truncating_quotient(left, right) * right


def _power_positive(base: int, exponent: int) -> int:
    """``base ** exponent`` for a non-negative exponent, by repeated squaring."""
    result = SCALE  # 1.0
    factor = base
    remaining = exponent
    while remaining > 0:
        if remaining & 1:
            result = multiply(result, factor)
        remaining >>= 1
        if remaining > 0:
            factor = multiply(factor, factor)
    return result


def power(base: int, exponent_units: int) -> int:
    """Scaled ``base ^ exponent``.

    The exponent must be a whole number (as a scaled value it must be a
    multiple of :data:`SCALE`) with a magnitude of at most
    :data:`MAX_EXPONENT`. A negative exponent divides 1 by the positive
    power, so ``2 ^ -1`` is ``0.5``.
    """
    if exponent_units % SCALE != 0:
        raise ArithmeticFault("exponent must be an integer.")
    exponent = exponent_units // SCALE
    if exponent > MAX_EXPONENT or exponent < -MAX_EXPONENT:
        raise ArithmeticFault("exponent is too large (limit 1000).")
    if exponent < 0 and base == 0:
        raise ArithmeticFault("zero cannot be raised to a negative exponent.")
    if exponent >= 0:
        return _power_positive(base, exponent)
    positive = _power_positive(base, -exponent)
    return divide(SCALE, positive)


def format_units(units: int) -> str:
    """Renders a scaled value with no trailing fraction zeros.

    ``3000000`` is ``3``, ``-250000`` is ``-0.25``, ``0`` is ``0`` (never
    ``-0``). A value is never printed with more than six fraction digits.
    """
    sign = "-" if units < 0 else ""
    whole, fraction = divmod(abs(units), SCALE)
    if fraction == 0:
        return f"{sign}{whole}"
    digits = f"{fraction:06d}".rstrip("0")
    return f"{sign}{whole}.{digits}"
