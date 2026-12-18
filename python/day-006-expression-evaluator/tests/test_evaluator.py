"""Tests for evaluation: variables, exact arithmetic and runtime errors."""

from __future__ import annotations

import unittest

from exprcalc.errors import ExpressionError
from exprcalc.evaluator import Evaluator
from exprcalc.numbers import SCALE, format_units
from exprcalc.parser import parse_program
from exprcalc.tokenizer import tokenize


def evaluate(text: str) -> list:
    return Evaluator().run(parse_program(tokenize(text)))


def strings(text: str) -> list:
    return [format_units(value) for value in evaluate(text)]


class EvaluationTests(unittest.TestCase):
    def test_basic_arithmetic(self) -> None:
        self.assertEqual(strings("1 + 2"), ["3"])
        self.assertEqual(strings("7 - 10"), ["-3"])
        self.assertEqual(strings("6 * 7"), ["42"])
        self.assertEqual(strings("1 / 8"), ["0.125"])
        self.assertEqual(strings("10 % 4"), ["2"])

    def test_exact_decimal_arithmetic(self) -> None:
        self.assertEqual(strings("0.1 + 0.2"), ["0.3"])
        self.assertEqual(strings("1.1 * 1.1"), ["1.21"])
        self.assertEqual(strings("1 - 0.999999"), ["0.000001"])
        self.assertEqual(strings("0.000001 / 2"), ["0.000001"])
        self.assertEqual(strings("-0.000001 / 2"), ["-0.000001"])
        self.assertEqual(strings("2 / 3"), ["0.666667"])
        self.assertEqual(strings("-2 / 3"), ["-0.666667"])

    def test_modulo_sign_follows_dividend(self) -> None:
        self.assertEqual(strings("7.5 % 2"), ["1.5"])
        self.assertEqual(strings("-7.5 % 2"), ["-1.5"])
        self.assertEqual(strings("7.5 % -2"), ["1.5"])
        self.assertEqual(strings("5 % 5"), ["0"])

    def test_power(self) -> None:
        self.assertEqual(strings("2 ^ 10"), ["1024"])
        self.assertEqual(strings("2 ^ -1"), ["0.5"])
        self.assertEqual(strings("4 ^ -2"), ["0.0625"])
        self.assertEqual(strings("0 ^ 0"), ["1"])
        self.assertEqual(strings("(-3) ^ 3"), ["-27"])
        self.assertEqual(strings("2.5 ^ 2"), ["6.25"])
        self.assertEqual(strings("2 ^ 3 ^ 2"), ["512"])

    def test_unary_and_formatting(self) -> None:
        self.assertEqual(strings("-0"), ["0"])
        self.assertEqual(strings("-(2 + 3)"), ["-5"])
        self.assertEqual(strings("+7"), ["7"])
        self.assertEqual(strings("1000000000000"), ["1000000000000"])
        self.assertEqual(strings("-1000000000000"), ["-1000000000000"])

    def test_multiple_results_in_order(self) -> None:
        self.assertEqual(strings("1; 2 + 3\n4 * 5"), ["1", "5", "20"])

    def test_assignment_is_silent(self) -> None:
        self.assertEqual(strings("x = 5"), [])
        evaluator = Evaluator()
        results = evaluator.run(parse_program(tokenize("x = 5; y = x * 2")))
        self.assertEqual(results, [])
        self.assertEqual(evaluator.variables["x"], 5 * SCALE)
        self.assertEqual(evaluator.variables["y"], 10 * SCALE)

    def test_variables_carry_across_statements(self) -> None:
        self.assertEqual(
            strings("x = 2; y = x ^ 3; y + x; x = 10; x * y"), ["10", "80"]
        )

    def test_variables_in_terms(self) -> None:
        evaluator = Evaluator()
        results = evaluator.run(parse_program(tokenize("price = 12.5; count = 4; price * count")))
        self.assertEqual([format_units(v) for v in results], ["50"])
        self.assertEqual(
            {k: format_units(v) for k, v in evaluator.variables.items()},
            {"price": "12.5", "count": "4"},
        )

    def test_assignment_replaces_value(self) -> None:
        evaluator = Evaluator()
        evaluator.run(parse_program(tokenize("x = 1; x = 2; x")))
        self.assertEqual(evaluator.variables["x"], 2 * SCALE)

    def test_empty_program(self) -> None:
        self.assertEqual(evaluate(""), [])
        self.assertEqual(evaluate(" ; ; \n"), [])


class EvaluationErrorTests(unittest.TestCase):
    def assert_error(self, text: str, line: int, column: int, message: str) -> None:
        with self.assertRaises(ExpressionError) as caught:
            evaluate(text)
        self.assertEqual(caught.exception.line, line)
        self.assertEqual(caught.exception.column, column)
        self.assertEqual(caught.exception.message, message)

    def test_undefined_variable(self) -> None:
        self.assert_error("1 + foo", 1, 5, "undefined variable 'foo'.")
        self.assert_error("a = b", 1, 5, "undefined variable 'b'.")

    def test_use_before_assignment(self) -> None:
        self.assert_error("x + 1; x = 2", 1, 1, "undefined variable 'x'.")

    def test_division_by_zero(self) -> None:
        self.assert_error("1 / 0", 1, 3, "division by zero.")
        self.assert_error("1 / (2 - 2)", 1, 3, "division by zero.")
        self.assert_error("5 % (3 - 3)", 1, 3, "division by zero.")
        self.assert_error("1 / 0.000000", 1, 3, "division by zero.")

    def test_zero_negative_power(self) -> None:
        self.assert_error(
            "0 ^ -1", 1, 3, "zero cannot be raised to a negative exponent."
        )
        self.assert_error("(5 - 5) ^ -2", 1, 9, "zero cannot be raised to a negative exponent.")

    def test_bad_exponent(self) -> None:
        self.assert_error("4 ^ 0.5", 1, 3, "exponent must be an integer.")
        self.assert_error("2 ^ 1001", 1, 3, "exponent is too large (limit 1000).")
        self.assert_error("2 ^ -1001", 1, 3, "exponent is too large (limit 1000).")

    def test_overflow(self) -> None:
        self.assert_error("1000000000000 + 1", 1, 15, "arithmetic overflow.")
        self.assert_error("1000000000000 * 2", 1, 15, "arithmetic overflow.")
        self.assert_error("1000000000000 / 0.001", 1, 15, "arithmetic overflow.")
        self.assert_error("2 ^ 100", 1, 3, "arithmetic overflow.")
        self.assert_error("2 ^ -100", 1, 3, "arithmetic overflow.")

    def test_left_to_right_error_order(self) -> None:
        self.assert_error("1 / 0 + missing", 1, 3, "division by zero.")
        self.assert_error("missing + 1 / 0", 1, 1, "undefined variable 'missing'.")

    def test_parse_error_wins_over_runtime_error(self) -> None:
        # Parsing finishes before evaluation starts, so the syntax error on
        # the second line is reported instead of the division by zero.
        self.assert_error("1 / 0\n(2 +", 2, 5, "unexpected end of input.")

    def test_error_does_not_print_partial_results(self) -> None:
        from exprcalc.cli import main
        import io

        out = io.StringIO()
        err = io.StringIO()
        status = main(argv=["-e", "1 + 1; 1 / 0"], stdout=out, stderr=err)
        self.assertEqual(status, 3)
        self.assertEqual(out.getvalue(), "")
        self.assertIn("division by zero.", err.getvalue())


if __name__ == "__main__":
    unittest.main()
