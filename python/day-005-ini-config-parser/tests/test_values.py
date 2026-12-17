"""Type inference: which bare values become integers, decimals and booleans."""

from __future__ import annotations

import unittest

from iniconf import values
from iniconf.values import BOOLEAN, DECIMAL, INTEGER, KINDS, STRING


class IntegerTests(unittest.TestCase):
    def test_kinds_are_in_report_order(self):
        self.assertEqual(KINDS, ("integer", "decimal", "boolean", "string"))

    def test_zero(self):
        self.assertTrue(values.is_integer_literal("0"))

    def test_negative_zero_is_a_literal(self):
        self.assertTrue(values.is_integer_literal("-0"))

    def test_signed_literals(self):
        self.assertTrue(values.is_integer_literal("+17"))
        self.assertTrue(values.is_integer_literal("-17"))

    def test_plain_number(self):
        self.assertTrue(values.is_integer_literal("42"))

    def test_long_number_keeps_being_a_number(self):
        text = "123456789012345678901234567890"
        self.assertTrue(values.is_integer_literal(text))
        self.assertEqual(values.infer(text), values.Value(INTEGER, text))

    def test_leading_zeros_are_not_a_number(self):
        self.assertFalse(values.is_integer_literal("007"))
        self.assertFalse(values.is_integer_literal("00"))

    def test_empty_and_signs_alone(self):
        for text in ("", "-", "+", "--1", "1-", "-+1"):
            self.assertFalse(values.is_integer_literal(text), text)

    def test_other_digit_systems_are_text(self):
        self.assertFalse(values.is_integer_literal("١٢٣"))

    def test_spaces_inside_are_text(self):
        self.assertFalse(values.is_integer_literal("4 2"))


class DecimalTests(unittest.TestCase):
    def test_plain_decimal(self):
        self.assertTrue(values.is_decimal_literal("1.5"))

    def test_signed_decimals(self):
        self.assertTrue(values.is_decimal_literal("-0.25"))
        self.assertTrue(values.is_decimal_literal("+2.75"))

    def test_trailing_zeros_are_kept(self):
        self.assertTrue(values.is_decimal_literal("1.00"))

    def test_point_needs_digits_on_both_sides(self):
        for text in (".5", "1.", ".", "+.5"):
            self.assertFalse(values.is_decimal_literal(text), text)
        for text in ("0.5", "-0.0"):
            self.assertTrue(values.is_decimal_literal(text), text)

    def test_exponents_are_text(self):
        self.assertFalse(values.is_decimal_literal("1e3"))
        self.assertFalse(values.is_decimal_literal("1.5e3"))

    def test_two_points_are_text(self):
        self.assertFalse(values.is_decimal_literal("1.2.3"))

    def test_leading_zeros_are_text(self):
        self.assertFalse(values.is_decimal_literal("01.5"))


class BooleanAndStringTests(unittest.TestCase):
    def test_lower_case_words_are_booleans(self):
        self.assertEqual(values.infer("true"), values.Value(BOOLEAN, "true"))
        self.assertEqual(values.infer("false"), values.Value(BOOLEAN, "false"))

    def test_other_cases_are_strings(self):
        for text in ("True", "TRUE", "False", "yes", "no", "on"):
            self.assertEqual(values.infer(text).kind, STRING, text)

    def test_empty_text_is_a_string(self):
        self.assertEqual(values.infer(""), values.Value(STRING, ""))

    def test_text_stays_text(self):
        for text in ("8kb", "1 000", "postgresql", "/var/www", "C:\\Temp"):
            self.assertEqual(values.infer(text), values.Value(STRING, text), text)

    def test_quoted_values_are_always_strings(self):
        self.assertEqual(values.string("123"), values.Value(STRING, "123"))
        self.assertEqual(values.string("true").kind, STRING)

    def test_infer_keeps_the_text_that_was_written(self):
        self.assertEqual(values.infer("-0.500").text, "-0.500")
        self.assertEqual(values.infer("+7").text, "+7")

    def test_inference_order_prefers_boolean_then_integer_then_decimal(self):
        self.assertEqual(values.infer("0").kind, INTEGER)
        self.assertEqual(values.infer("0.0").kind, DECIMAL)
        self.assertEqual(values.infer("false").kind, BOOLEAN)


if __name__ == "__main__":
    unittest.main()
