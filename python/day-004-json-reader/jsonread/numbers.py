"""Comparing JSON number literals exactly.

JSON numbers are held as the text that was written, so the summary's minimum
and maximum cannot be decided by converting to ``float``: ``1e400`` overflows,
and two literals that differ in the 17th digit collapse to the same double.

Each literal is decomposed into ``sign × digits × 10^exponent``:

* the sign is ``-1``, ``0`` (for any spelling of zero, including ``-0.0e5``)
  or ``1``;
* ``digits`` has no leading and no trailing zeros;
* the exponent is an arbitrary-precision signed integer, built by adding the
  small offset ``len(digits) - len(fraction) + trailing_zeros`` to the literal
  exponent. It is kept as decimal text with no leading zeros, so an exponent
  with a hundred digits compares just as correctly as ``1e3``.

Two non-zero magnitudes compare by ``len(digits) + exponent`` — the position of
the most significant digit — and then by the digits padded on the right with
zeros. No big-integer library is needed, and the algorithm is the same in
Python, Java and C. Python's own ``int`` is not used for the exponent because
CPython limits the length of a string it will convert to an integer.
"""

from __future__ import annotations

from typing import Tuple

# A signed decimal integer as (sign, digits): sign is -1, 0 or 1; digits has no
# leading zeros and is "" exactly when sign is 0.

SignedDecimal = Tuple[int, str]


def _strip_leading_zeros(digits: str) -> str:
    stripped = digits.lstrip("0")
    return stripped


def _compare_unsigned(a: str, b: str) -> int:
    """Compares two normalized unsigned decimal strings."""
    if len(a) != len(b):
        return -1 if len(a) < len(b) else 1
    if a == b:
        return 0
    return -1 if a < b else 1


def _add_unsigned(a: str, b: str) -> str:
    """Adds two normalized unsigned decimal strings."""
    i = len(a) - 1
    j = len(b) - 1
    carry = 0
    out = []
    while i >= 0 or j >= 0 or carry:
        total = carry
        if i >= 0:
            total += ord(a[i]) - 48
            i -= 1
        if j >= 0:
            total += ord(b[j]) - 48
            j -= 1
        out.append(chr(48 + total % 10))
        carry = total // 10
    return "".join(reversed(out)).lstrip("0") or "0"


def _subtract_unsigned(a: str, b: str) -> str:
    """Returns ``a - b`` for normalized unsigned decimals with ``a >= b``."""
    i = len(a) - 1
    j = len(b) - 1
    borrow = 0
    out = []
    while i >= 0:
        digit = (ord(a[i]) - 48) - borrow
        if j >= 0:
            digit -= ord(b[j]) - 48
            j -= 1
        if digit < 0:
            digit += 10
            borrow = 1
        else:
            borrow = 0
        out.append(chr(48 + digit))
        i -= 1
    return "".join(reversed(out)).lstrip("0") or "0"


def _normalize(sign: int, digits: str) -> SignedDecimal:
    digits = digits.lstrip("0")
    if not digits:
        return 0, ""
    return sign, digits


def _signed_add(a: SignedDecimal, b: SignedDecimal) -> SignedDecimal:
    """Adds two signed decimal integers."""
    sign_a, digits_a = a
    sign_b, digits_b = b
    if sign_a == 0:
        return b
    if sign_b == 0:
        return a
    if sign_a == sign_b:
        return _normalize(sign_a, _add_unsigned(digits_a, digits_b))
    order = _compare_unsigned(digits_a, digits_b)
    if order == 0:
        return 0, ""
    if order > 0:
        return _normalize(sign_a, _subtract_unsigned(digits_a, digits_b))
    return _normalize(sign_b, _subtract_unsigned(digits_b, digits_a))


def _signed_from_int(value: int) -> SignedDecimal:
    if value == 0:
        return 0, ""
    sign = 1 if value > 0 else -1
    return _normalize(sign, str(abs(value)))


def decompose(literal: str) -> Tuple[int, str, SignedDecimal]:
    """Returns ``(sign, digits, scale)`` for a valid JSON number literal.

    ``scale`` is the exponent placed before ``digits``: for ``0.00120`` the
    digits are ``12`` and the scale is ``-2`` (``12`` padded to ``120`` starts
    two places after the decimal point).
    """
    sign = 1
    body = literal
    if body.startswith("-"):
        sign = -1
        body = body[1:]

    exponent_text = ""
    for marker in ("e", "E"):
        index = body.find(marker)
        if index >= 0:
            exponent_text = body[index + 1 :]
            body = body[:index]
            break

    if exponent_text == "":
        exponent: SignedDecimal = (0, "")
    elif exponent_text.startswith("-"):
        exponent = _normalize(-1, exponent_text[1:])
    elif exponent_text.startswith("+"):
        exponent = _normalize(1, exponent_text[1:])
    else:
        exponent = _normalize(1, exponent_text)

    dot = body.find(".")
    if dot >= 0:
        integer_part = body[:dot]
        fraction_part = body[dot + 1 :]
    else:
        integer_part = body
        fraction_part = ""

    raw_digits = integer_part + fraction_part
    digits = raw_digits.lstrip("0")
    if not digits:
        return 0, "", (0, "")

    trailing = len(digits) - len(digits.rstrip("0"))
    if trailing:
        digits = digits[: len(digits) - trailing]

    offset = len(digits) + trailing - len(fraction_part)
    scale = _signed_add(exponent, _signed_from_int(offset))
    return sign, digits, scale


def _compare_signed(a: SignedDecimal, b: SignedDecimal) -> int:
    sign_a, digits_a = a
    sign_b, digits_b = b
    if sign_a != sign_b:
        return -1 if sign_a < sign_b else 1
    if sign_a == 0:
        return 0
    order = _compare_unsigned(digits_a, digits_b)
    return order if sign_a > 0 else -order


def _compare_magnitude(
    digits_a: str, scale_a: SignedDecimal, digits_b: str, scale_b: SignedDecimal
) -> int:
    """Compares two positive magnitudes; returns -1, 0 or 1."""
    order = _compare_signed(scale_a, scale_b)
    if order != 0:
        return order

    width = max(len(digits_a), len(digits_b))
    padded_a = digits_a.ljust(width, "0")
    padded_b = digits_b.ljust(width, "0")
    if padded_a == padded_b:
        return 0
    return -1 if padded_a < padded_b else 1


def compare_numbers(a: str, b: str) -> int:
    """Compares two JSON number literals by exact mathematical value.

    Returns ``-1`` when ``a < b``, ``0`` when they are equal (``1``, ``1.0``
    and ``1e0`` all compare equal) and ``1`` when ``a > b``.
    """
    sign_a, digits_a, scale_a = decompose(a)
    sign_b, digits_b, scale_b = decompose(b)

    if sign_a != sign_b:
        return -1 if sign_a < sign_b else 1
    if sign_a == 0:
        return 0

    magnitude = _compare_magnitude(digits_a, scale_a, digits_b, scale_b)
    return magnitude if sign_a > 0 else -magnitude
