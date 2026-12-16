"""Exact comparison of JSON number literals."""

from __future__ import annotations

import unittest

from jsonread.numbers import compare_numbers, decompose


def scale_value(scale):
    sign, digits = scale
    if sign == 0:
        return 0
    return sign * int(digits)


class DecomposeTests(unittest.TestCase):
    def test_integer(self):
        sign, digits, scale = decompose("123")
        self.assertEqual((sign, digits), (1, "123"))
        self.assertEqual(scale_value(scale), 3)

    def test_negative(self):
        sign, digits, scale = decompose("-12.50")
        self.assertEqual((sign, digits), (-1, "125"))
        self.assertEqual(scale_value(scale), 2)

    def test_zero_spellings(self):
        for text in ["0", "-0", "0.0", "-0.000", "0e10", "-0.0e-5"]:
            with self.subTest(text=text):
                self.assertEqual(decompose(text)[0], 0)
                self.assertEqual(decompose(text)[2], (0, ""))

    def test_trailing_zeros_move_into_scale(self):
        sign, digits, scale = decompose("1200")
        self.assertEqual((sign, digits), (1, "12"))
        self.assertEqual(scale_value(scale), 4)

    def test_fraction_scale(self):
        sign, digits, scale = decompose("0.00120")
        self.assertEqual((sign, digits), (1, "12"))
        self.assertEqual(scale_value(scale), -2)

    def test_exponent_sign(self):
        self.assertEqual(scale_value(decompose("1e+3")[2]), 4)
        self.assertEqual(scale_value(decompose("1E-3")[2]), -2)

    def test_huge_exponent_keeps_every_digit(self):
        sign, _, scale = decompose("1e" + "9" * 40)
        self.assertEqual(sign, 1)
        self.assertEqual(scale, (1, "1" + "0" * 40))
        negative = decompose("1e-" + "9" * 40)[2]
        self.assertEqual(negative, (-1, "9" * 39 + "8"))


class CompareTests(unittest.TestCase):
    def test_equal_spellings(self):
        for a, b in [("1", "1.0"), ("1", "1e0"), ("0.1", "1e-1"), ("100", "1e2"),
                     ("1.2300", "1.23"), ("12e3", "12000"), ("-1.5", "-15e-1")]:
            with self.subTest(a=a, b=b):
                self.assertEqual(compare_numbers(a, b), 0)

    def test_zero_spellings_are_equal(self):
        self.assertEqual(compare_numbers("0", "-0"), 0)
        self.assertEqual(compare_numbers("0.0", "0e5"), 0)
        self.assertEqual(compare_numbers("-0", "-0.0"), 0)

    def test_ordering(self):
        self.assertEqual(compare_numbers("1", "2"), -1)
        self.assertEqual(compare_numbers("2", "1"), 1)
        self.assertEqual(compare_numbers("-1", "1"), -1)
        self.assertEqual(compare_numbers("1", "-1"), 1)
        self.assertEqual(compare_numbers("-2", "-1"), -1)
        self.assertEqual(compare_numbers("-1", "-2"), 1)

    def test_decimal_decides_first(self):
        self.assertEqual(compare_numbers("100", "99.999"), 1)
        self.assertEqual(compare_numbers("0.0001", "1e-5"), 1)
        self.assertEqual(compare_numbers("1e10", "9e9"), 1)

    def test_same_scale_compares_digits(self):
        self.assertEqual(compare_numbers("123", "124"), -1)
        self.assertEqual(compare_numbers("123.45", "123.46"), -1)
        self.assertEqual(compare_numbers("1.0000000000000000001", "1.0"), 1)

    def test_large_exponents(self):
        self.assertEqual(compare_numbers("1e400", "9.9e399"), 1)
        self.assertEqual(compare_numbers("1e-400", "2e-400"), -1)
        self.assertEqual(compare_numbers("1e400", "1e-400"), 1)
        self.assertEqual(compare_numbers("-1e400", "-1e-400"), -1)

    def test_huge_exponent_digits(self):
        self.assertEqual(compare_numbers("1e" + "9" * 30, "9e" + "9" * 29), 1)
        self.assertEqual(compare_numbers("-1e" + "9" * 30, "-9e" + "9" * 29), -1)
        self.assertEqual(compare_numbers("1e" + "9" * 30, "2e" + "9" * 30), -1)

    def test_huge_negative_exponents(self):
        self.assertEqual(compare_numbers("1e-" + "9" * 30, "2e-" + "9" * 30), -1)
        self.assertEqual(compare_numbers("1e-" + "9" * 30, "1e-" + "9" * 29), -1)

    def test_huge_exponents_that_differ_by_a_little(self):
        self.assertEqual(compare_numbers("1e1000000000000000001", "1e1000000000000000000"), 1)
        self.assertEqual(compare_numbers("10e1000000000000000000", "1e1000000000000000001"), 0)

    def test_long_fraction_with_exponent(self):
        self.assertEqual(compare_numbers("1" + "0" * 20 + "e-20", "1"), 0)
        self.assertEqual(compare_numbers("1" + "0" * 20 + "e-21", "1"), -1)


if __name__ == "__main__":
    unittest.main()
