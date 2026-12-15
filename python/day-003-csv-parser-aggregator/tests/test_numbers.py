"""Exact numbers: what counts as one, and how the digits come out."""

from __future__ import annotations

import unittest

from csvagg.numbers import (
    MAX_MAGNITUDE,
    SCALE,
    format_hundredths,
    format_scaled,
    format_value,
    mean_hundredths,
    parse_decimal,
    parse_integer,
    round_half_away,
    truncating_quotient,
)


class ParseIntegerTests(unittest.TestCase):
    def test_plain(self):
        self.assertEqual(parse_integer("0"), 0)

    def test_positive_sign(self):
        self.assertEqual(parse_integer("+42"), 42)

    def test_negative(self):
        self.assertEqual(parse_integer("-42"), -42)

    def test_leading_zeros(self):
        self.assertEqual(parse_integer("007"), 7)

    def test_negative_zero(self):
        self.assertEqual(parse_integer("-0"), 0)

    def test_largest_accepted(self):
        self.assertEqual(parse_integer(str(MAX_MAGNITUDE)), MAX_MAGNITUDE)

    def test_smallest_accepted(self):
        self.assertEqual(parse_integer(str(-MAX_MAGNITUDE)), -MAX_MAGNITUDE)

    def test_too_large(self):
        self.assertIsNone(parse_integer(str(MAX_MAGNITUDE + 1)))

    def test_too_small(self):
        self.assertIsNone(parse_integer(str(-MAX_MAGNITUDE - 1)))

    def test_decimal_is_not_an_integer(self):
        self.assertIsNone(parse_integer("1.0"))

    def test_exponent_is_not_an_integer(self):
        self.assertIsNone(parse_integer("1e3"))

    def test_surrounding_spaces_are_not_a_number(self):
        self.assertIsNone(parse_integer(" 5"))
        self.assertIsNone(parse_integer("5 "))

    def test_thousands_separator_is_not_a_number(self):
        self.assertIsNone(parse_integer("1,000"))

    def test_empty_and_sign_only(self):
        for text in ("", "+", "-"):
            with self.subTest(text=text):
                self.assertIsNone(parse_integer(text))

    def test_non_ascii_digits_are_not_numbers(self):
        for text in ("١٢٣", "１２３", "٣"):
            with self.subTest(text=text):
                self.assertIsNone(parse_integer(text))

    def test_letters_are_not_numbers(self):
        self.assertIsNone(parse_integer("12a"))


class ParseDecimalTests(unittest.TestCase):
    def test_plain_decimal(self):
        self.assertEqual(parse_decimal("1.5"), 1_500_000)

    def test_negative_decimal(self):
        self.assertEqual(parse_decimal("-0.125"), -125_000)

    def test_leading_point(self):
        self.assertEqual(parse_decimal(".5"), 500_000)

    def test_plus_sign(self):
        self.assertEqual(parse_decimal("+3.25"), 3_250_000)

    def test_integer_form(self):
        self.assertEqual(parse_decimal("12"), 12 * SCALE)

    def test_six_fraction_digits(self):
        self.assertEqual(parse_decimal("0.123456"), 123_456)

    def test_seven_fraction_digits_are_rejected(self):
        self.assertIsNone(parse_decimal("0.1234567"))

    def test_trailing_point_is_rejected(self):
        self.assertIsNone(parse_decimal("1."))

    def test_two_points(self):
        self.assertIsNone(parse_decimal("1.2.3"))

    def test_point_only(self):
        self.assertIsNone(parse_decimal("."))

    def test_exponent_is_rejected(self):
        self.assertIsNone(parse_decimal("1e3"))

    def test_surrounding_spaces_are_rejected(self):
        self.assertIsNone(parse_decimal(" 1.5"))

    def test_comma_decimal_is_rejected(self):
        self.assertIsNone(parse_decimal("1,5"))

    def test_largest_magnitude(self):
        self.assertEqual(parse_decimal("1000000000000"), MAX_MAGNITUDE * SCALE)

    def test_beyond_largest_magnitude(self):
        self.assertIsNone(parse_decimal("1000000000000.000001"))

    def test_sign_only(self):
        for text in ("-", "+", ""):
            with self.subTest(text=text):
                self.assertIsNone(parse_decimal(text))

    def test_non_ascii_digits(self):
        self.assertIsNone(parse_decimal("١.٥"))


class FormattingTests(unittest.TestCase):
    def test_scaled_whole_number(self):
        self.assertEqual(format_scaled(2_000_000), "2")

    def test_scaled_one_and_a_half(self):
        self.assertEqual(format_scaled(1_500_000), "1.5")

    def test_scaled_trailing_zeros_are_dropped(self):
        self.assertEqual(format_scaled(1_250_000), "1.25")

    def test_scaled_negative(self):
        self.assertEqual(format_scaled(-250_000), "-0.25")

    def test_scaled_zero(self):
        self.assertEqual(format_scaled(0), "0")

    def test_scaled_smallest_unit(self):
        self.assertEqual(format_scaled(1), "0.000001")

    def test_scaled_negative_smallest_unit(self):
        self.assertEqual(format_scaled(-1), "-0.000001")

    def test_integer_column_value(self):
        self.assertEqual(format_value(-7, False), "-7")

    def test_decimal_column_value(self):
        self.assertEqual(format_value(1_500_000, True), "1.5")

    def test_hundredths_whole(self):
        self.assertEqual(format_hundredths(100), "1.00")

    def test_hundredths_padded(self):
        self.assertEqual(format_hundredths(5), "0.05")

    def test_hundredths_negative(self):
        self.assertEqual(format_hundredths(-450), "-4.50")

    def test_hundredths_zero(self):
        self.assertEqual(format_hundredths(0), "0.00")

    def test_hundredths_negative_zero_is_not_signed(self):
        self.assertEqual(format_hundredths(-0), "0.00")

    def test_hundredths_large(self):
        self.assertEqual(format_hundredths(123_456), "1234.56")


class RoundingTests(unittest.TestCase):
    def test_truncation_toward_zero(self):
        self.assertEqual(truncating_quotient(7, 2), 3)
        self.assertEqual(truncating_quotient(-7, 2), -3)

    def test_half_away_from_zero(self):
        self.assertEqual(round_half_away(1, 2), 1)
        self.assertEqual(round_half_away(3, 2), 2)
        self.assertEqual(round_half_away(-1, 2), -1)
        self.assertEqual(round_half_away(-3, 2), -2)

    def test_below_half(self):
        self.assertEqual(round_half_away(1, 3), 0)
        self.assertEqual(round_half_away(-1, 3), 0)

    def test_above_half(self):
        self.assertEqual(round_half_away(2, 3), 1)
        self.assertEqual(round_half_away(-2, 3), -1)

    def test_exact(self):
        self.assertEqual(round_half_away(8, 2), 4)
        self.assertEqual(round_half_away(0, 5), 0)


class MeanTests(unittest.TestCase):
    def test_integer_mean(self):
        self.assertEqual(mean_hundredths(36, 8, False), 450)

    def test_integer_mean_rounds_half_up(self):
        self.assertEqual(mean_hundredths(9, 8, False), 113)

    def test_integer_mean_negative_rounds_away_from_zero(self):
        self.assertEqual(mean_hundredths(-9, 8, False), -113)

    def test_integer_mean_zero(self):
        self.assertEqual(mean_hundredths(0, 3, False), 0)

    def test_decimal_mean(self):
        self.assertEqual(mean_hundredths(576_750_000, 7, True), 8239)

    def test_decimal_mean_negative(self):
        self.assertEqual(mean_hundredths(-4_500_000, 1, True), -450)

    def test_decimal_mean_of_tiny_values_rounds_to_zero(self):
        self.assertEqual(mean_hundredths(1, 3, True), 0)

    def test_integer_mean_of_one_value(self):
        self.assertEqual(mean_hundredths(7, 1, False), 700)


if __name__ == "__main__":
    unittest.main()
