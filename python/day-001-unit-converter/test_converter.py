"""Unit tests for converter.py — run with: python3 -m unittest"""

import io
import math
import unittest
from contextlib import redirect_stderr, redirect_stdout

import converter


class NormalizeUnitTests(unittest.TestCase):
    def test_symbol_passes_through(self):
        self.assertEqual(converter.normalize_unit("km"), "km")

    def test_case_and_spaces_are_ignored(self):
        self.assertEqual(converter.normalize_unit("  KM "), "km")

    def test_alias_is_expanded(self):
        self.assertEqual(converter.normalize_unit("Kilometers"), "km")
        self.assertEqual(converter.normalize_unit("pound"), "lb")
        self.assertEqual(converter.normalize_unit("celsius"), "c")

    def test_empty_unit_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.normalize_unit("   ")


class ParseValueTests(unittest.TestCase):
    def test_integer_and_decimal(self):
        self.assertEqual(converter.parse_value("10"), 10.0)
        self.assertAlmostEqual(converter.parse_value(" -3.5 "), -3.5)

    def test_scientific_notation(self):
        self.assertAlmostEqual(converter.parse_value("1e3"), 1000.0)

    def test_text_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.parse_value("ten")

    def test_empty_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.parse_value("")

    def test_infinity_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.parse_value("inf")

    def test_overflow_is_rejected(self):
        with self.assertRaises(converter.ConversionError) as ctx:
            converter.parse_value("1e999")
        self.assertIn("finite", str(ctx.exception))

    def test_underscores_are_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.parse_value("1_000")


class ConvertTests(unittest.TestCase):
    def test_length_metric(self):
        self.assertAlmostEqual(converter.convert(1, "km", "m"), 1000.0)
        self.assertAlmostEqual(converter.convert(250, "cm", "m"), 2.5)

    def test_length_imperial(self):
        self.assertAlmostEqual(converter.convert(1, "mi", "ft"), 5280.0)
        self.assertAlmostEqual(converter.convert(12, "in", "ft"), 1.0)

    def test_mass(self):
        self.assertAlmostEqual(converter.convert(1, "kg", "lb"), 2.2046226218, places=9)
        self.assertAlmostEqual(converter.convert(1000, "g", "kg"), 1.0)

    def test_temperature(self):
        self.assertAlmostEqual(converter.convert(100, "c", "f"), 212.0)
        self.assertAlmostEqual(converter.convert(32, "f", "c"), 0.0)
        self.assertAlmostEqual(converter.convert(0, "c", "k"), 273.15)
        self.assertAlmostEqual(converter.convert(300, "k", "c"), 26.85)

    def test_volume(self):
        self.assertAlmostEqual(converter.convert(1, "l", "ml"), 1000.0)
        self.assertAlmostEqual(converter.convert(2, "cup", "ml"), 473.176473, places=6)

    def test_round_trip_returns_original(self):
        for category in converter._UNITS.values():  # internal table, same category only
            symbols = sorted(category)
            for source in symbols:
                for target in symbols:
                    back = converter.convert(
                        converter.convert(42.5, source, target), target, source
                    )
                    self.assertAlmostEqual(back, 42.5, places=9, msg=f"{source}->{target}")

    def test_mixed_categories_are_rejected(self):
        with self.assertRaises(converter.ConversionError) as ctx:
            converter.convert(1, "km", "kg")
        self.assertIn("length", str(ctx.exception))
        self.assertIn("mass", str(ctx.exception))

    def test_unknown_unit_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.convert(1, "parsec", "km")

    def test_bool_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.convert(True, "m", "km")

    def test_non_finite_value_is_rejected(self):
        with self.assertRaises(converter.ConversionError):
            converter.convert(math.inf, "m", "km")

    def test_below_absolute_zero_is_rejected(self):
        with self.assertRaises(converter.ConversionError) as ctx:
            converter.convert(-300, "c", "k")
        self.assertIn("absolute zero", str(ctx.exception))

    def test_aliases_work_in_convert(self):
        self.assertAlmostEqual(converter.convert(1, "kilometer", "meter"), 1000.0)


class FormatValueTests(unittest.TestCase):
    def test_significant_digits(self):
        self.assertEqual(converter.format_value(6.213711922, 6), "6.21371")

    def test_no_negative_zero(self):
        self.assertEqual(converter.format_value(-0.0, 3), "0")

    def test_precision_must_be_positive(self):
        with self.assertRaises(converter.ConversionError):
            converter.format_value(1.0, 0)


class ConvertTextTests(unittest.TestCase):
    def test_full_line(self):
        self.assertEqual(converter.convert_text("100", "c", "f"), "100 c = 212 f")

    def test_bad_value(self):
        with self.assertRaises(converter.ConversionError):
            converter.convert_text("abc", "m", "km")


class CliTests(unittest.TestCase):
    def _run(self, *argv):
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            code = converter.main(list(argv))
        return code, out.getvalue(), err.getvalue()

    def test_conversion(self):
        code, out, _ = self._run("10", "km", "mi")
        self.assertEqual(code, 0)
        self.assertEqual(out.strip(), "10 km = 6.21371 mi")

    def test_precision_option(self):
        code, out, _ = self._run("10", "km", "mi", "-p", "3")
        self.assertEqual(code, 0)
        self.assertEqual(out.strip(), "10 km = 6.21 mi")

    def test_list_all(self):
        code, out, _ = self._run("--list")
        self.assertEqual(code, 0)
        for category in ("length", "mass", "temperature", "volume"):
            self.assertIn(category, out)

    def test_list_one_category(self):
        code, out, _ = self._run("--list", "temperature")
        self.assertEqual(code, 0)
        self.assertIn("temperature:", out)
        for symbol in converter.units_in("temperature"):
            self.assertIn(symbol, out)

    def test_list_unknown_category(self):
        code, _, err = self._run("--list", "speed")
        self.assertEqual(code, 2)
        self.assertIn("Unknown category", err)

    def test_bad_conversion_exits_nonzero(self):
        code, _, err = self._run("5", "kg", "km")
        self.assertEqual(code, 2)
        self.assertIn("Cannot convert", err)

    def test_missing_unit_exits_with_usage_error(self):
        with self.assertRaises(SystemExit) as ctx:
            with redirect_stderr(io.StringIO()):
                converter.main(["5", "kg"])
        self.assertEqual(ctx.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
