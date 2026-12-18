"""Tests for the scaled-integer arithmetic."""

from __future__ import annotations

import unittest

from exprcalc import numbers
from exprcalc.numbers import (
    MAX_UNITS,
    SCALE,
    ArithmeticFault,
    add,
    divide,
    format_units,
    modulo,
    multiply,
    negate,
    power,
    round_half_away,
    subtract,
    truncating_quotient,
)


class FormatTests(unittest.TestCase):
    def test_integer_units(self) -> None:
        self.assertEqual(format_units(0), "0")
        self.assertEqual(format_units(3 * SCALE), "3")
        self.assertEqual(format_units(-3 * SCALE), "-3")

    def test_trimmed_decimals(self) -> None:
        self.assertEqual(format_units(3_500_000), "3.5")
        self.assertEqual(format_units(-250_000), "-0.25")
        self.assertEqual(format_units(1), "0.000001")
        self.assertEqual(format_units(-1), "-0.000001")

    def test_max_value(self) -> None:
        self.assertEqual(format_units(MAX_UNITS), "1000000000000")
        self.assertEqual(format_units(-MAX_UNITS), "-1000000000000")

    def test_no_negative_zero(self) -> None:
        self.assertEqual(format_units(-0), "0")


class RoundingTests(unittest.TestCase):
    def test_half_away_from_zero(self) -> None:
        self.assertEqual(round_half_away(1, 2), 1)
        self.assertEqual(round_half_away(-1, 2), -1)
        self.assertEqual(round_half_away(3, 2), 2)
        self.assertEqual(round_half_away(-3, 2), -2)
        self.assertEqual(round_half_away(5, 3), 2)
        self.assertEqual(round_half_away(-5, 3), -2)

    def test_truncating_quotient(self) -> None:
        self.assertEqual(truncating_quotient(7, 2), 3)
        self.assertEqual(truncating_quotient(-7, 2), -3)
        self.assertEqual(truncating_quotient(7, -2), -3)
        self.assertEqual(truncating_quotient(-7, -2), 3)


class ArithmeticTests(unittest.TestCase):
    def test_add_and_subtract(self) -> None:
        self.assertEqual(add(1_500_000, 2_250_000), 3_750_000)
        self.assertEqual(subtract(2 * SCALE, 3_500_000), -1_500_000)

    def test_exact_decimal_sum(self) -> None:
        self.assertEqual(format_units(add(100_000, 200_000)), "0.3")

    def test_multiply_rounds(self) -> None:
        self.assertEqual(format_units(multiply(2 * SCALE, 3 * SCALE)), "6")
        self.assertEqual(format_units(multiply(100_000, 200_000)), "0.02")
        self.assertEqual(format_units(multiply(1, SCALE)), "0.000001")
        self.assertEqual(format_units(multiply(1_500_000, 2_000_000)), "3")
        self.assertEqual(multiply(3, 2), 0)

    def test_multiply_round_ties_away(self) -> None:
        # 0.000001 * 0.5 is not representable in literals, but 1 * 500000 / 1e6 = 0.5
        self.assertEqual(multiply(1, 500_000), 1)
        self.assertEqual(multiply(-1, 500_000), -1)

    def test_divide(self) -> None:
        self.assertEqual(format_units(divide(SCALE, 2 * SCALE)), "0.5")
        self.assertEqual(format_units(divide(2 * SCALE, 3 * SCALE)), "0.666667")
        self.assertEqual(format_units(divide(-2 * SCALE, 3 * SCALE)), "-0.666667")
        self.assertEqual(format_units(divide(1 * SCALE, -3 * SCALE)), "-0.333333")
        self.assertEqual(format_units(divide(-1 * SCALE, -4 * SCALE)), "0.25")

    def test_divide_by_zero(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            divide(1, 0)
        self.assertEqual(str(caught.exception), "division by zero.")

    def test_modulo_truncating(self) -> None:
        self.assertEqual(format_units(modulo(7_500_000, 2 * SCALE)), "1.5")
        self.assertEqual(format_units(modulo(-7_500_000, 2 * SCALE)), "-1.5")
        self.assertEqual(format_units(modulo(7_500_000, -2 * SCALE)), "1.5")
        self.assertEqual(format_units(modulo(-7_500_000, -2 * SCALE)), "-1.5")

    def test_modulo_by_zero(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            modulo(1, 0)
        self.assertEqual(str(caught.exception), "division by zero.")

    def test_negate(self) -> None:
        self.assertEqual(negate(5 * SCALE), -5 * SCALE)
        self.assertEqual(negate(0), 0)


class OverflowTests(unittest.TestCase):
    def test_add_overflow(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            add(MAX_UNITS, 1)
        self.assertEqual(str(caught.exception), "arithmetic overflow.")

    def test_subtract_overflow(self) -> None:
        with self.assertRaises(ArithmeticFault):
            subtract(-MAX_UNITS, 1)

    def test_multiply_overflow(self) -> None:
        with self.assertRaises(ArithmeticFault):
            multiply(MAX_UNITS, 2 * SCALE)

    def test_divide_overflow(self) -> None:
        with self.assertRaises(ArithmeticFault):
            divide(MAX_UNITS, SCALE // 1000)

    def test_exact_limit_is_allowed(self) -> None:
        self.assertEqual(add(MAX_UNITS - 1, 1), MAX_UNITS)


class PowerTests(unittest.TestCase):
    def test_small_powers(self) -> None:
        self.assertEqual(power(2 * SCALE, 10 * SCALE), 1024 * SCALE)
        self.assertEqual(power(2 * SCALE, 0), SCALE)
        self.assertEqual(power(0, 0), SCALE)
        self.assertEqual(power(0, 5 * SCALE), 0)

    def test_negative_exponent(self) -> None:
        self.assertEqual(format_units(power(2 * SCALE, -1 * SCALE)), "0.5")
        self.assertEqual(format_units(power(4 * SCALE, -1 * SCALE)), "0.25")
        self.assertEqual(format_units(power(2 * SCALE, -10 * SCALE)), "0.000977")

    def test_fractional_exponent_rejected(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            power(4 * SCALE, 500_000)
        self.assertEqual(str(caught.exception), "exponent must be an integer.")

    def test_huge_exponent_rejected(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            power(2 * SCALE, 1001 * SCALE)
        self.assertEqual(str(caught.exception), "exponent is too large (limit 1000).")

    def test_negative_huge_exponent_rejected(self) -> None:
        with self.assertRaises(ArithmeticFault):
            power(2 * SCALE, -1001 * SCALE)

    def test_zero_negative_exponent(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            power(0, -1 * SCALE)
        self.assertEqual(
            str(caught.exception), "zero cannot be raised to a negative exponent."
        )

    def test_overflow_during_power(self) -> None:
        with self.assertRaises(ArithmeticFault) as caught:
            power(2 * SCALE, 100 * SCALE)
        self.assertEqual(str(caught.exception), "arithmetic overflow.")

    def test_constant_scale_value(self) -> None:
        self.assertEqual(numbers.SCALE, 1_000_000)


if __name__ == "__main__":
    unittest.main()
