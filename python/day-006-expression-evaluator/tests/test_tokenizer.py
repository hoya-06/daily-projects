"""Tests for the tokenizer's tokens and positions."""

from __future__ import annotations

import unittest

from exprcalc.errors import ExpressionError
from exprcalc.tokenizer import Kind, describe, tokenize


def kinds(text: str) -> list:
    return [token.kind for token in tokenize(text)]


class TokenTests(unittest.TestCase):
    def test_empty_input_is_only_eof(self) -> None:
        tokens = tokenize("")
        self.assertEqual(len(tokens), 1)
        self.assertEqual(tokens[0].kind, Kind.EOF)
        self.assertEqual((tokens[0].line, tokens[0].column), (1, 1))

    def test_whitespace_only(self) -> None:
        self.assertEqual(kinds("   \t  "), [Kind.EOF])

    def test_operators(self) -> None:
        self.assertEqual(
            kinds("+ - * / % ^ ( ) = ;"),
            [
                Kind.PLUS,
                Kind.MINUS,
                Kind.STAR,
                Kind.SLASH,
                Kind.PERCENT,
                Kind.CARET,
                Kind.LPAREN,
                Kind.RPAREN,
                Kind.EQUALS,
                Kind.SEP,
                Kind.EOF,
            ],
        )

    def test_integers_and_decimals(self) -> None:
        tokens = tokenize("12 0 3.5 0.125 007")
        self.assertEqual(tokens[0].units, 12_000_000)
        self.assertEqual(tokens[0].text, "12")
        self.assertEqual(tokens[1].units, 0)
        self.assertEqual(tokens[2].units, 3_500_000)
        self.assertEqual(tokens[3].units, 125_000)
        self.assertEqual(tokens[4].units, 7_000_000)

    def test_maximum_literal(self) -> None:
        self.assertEqual(tokenize("1000000000000")[0].units, 10**18)

    def test_identifiers_keep_their_text(self) -> None:
        tokens = tokenize("x _y value_2")
        self.assertEqual(tokens[0].text, "x")
        self.assertEqual(tokens[1].text, "_y")
        self.assertEqual(tokens[2].text, "value_2")

    def test_newline_styles(self) -> None:
        tokens = tokenize("1\n2\r\n3\r4")
        seps = [t for t in tokens if t.kind == Kind.SEP]
        self.assertEqual(len(seps), 3)
        self.assertEqual([(s.line, s.column) for s in seps], [(1, 2), (2, 2), (3, 2)])

    def test_positions_are_code_points(self) -> None:
        # Korean text in the line does not count as more than one column each.
        with self.assertRaises(ExpressionError) as caught:
            tokenize("1 + 가")
        self.assertEqual((caught.exception.line, caught.exception.column), (1, 5))

    def test_describe(self) -> None:
        tokens = tokenize("12 x + ;")
        self.assertEqual(describe(tokens[0]), "number '12'")
        self.assertEqual(describe(tokens[1]), "identifier 'x'")
        self.assertEqual(describe(tokens[2]), "'+'")
        self.assertEqual(describe(tokens[3]), "end of statement")
        self.assertEqual(describe(tokens[4]), "end of input")

    def test_eof_position_after_newline(self) -> None:
        tokens = tokenize("1 +\r\n")
        self.assertEqual(tokens[-1].kind, Kind.EOF)
        self.assertEqual((tokens[-1].line, tokens[-1].column), (2, 1))

    def test_comment_runs_to_end_of_line(self) -> None:
        tokens = tokenize("1 + 2 # a note\n3")
        self.assertEqual(
            [t.kind for t in tokens],
            [Kind.NUMBER, Kind.PLUS, Kind.NUMBER, Kind.SEP, Kind.NUMBER, Kind.EOF],
        )

    def test_comment_at_end_of_input(self) -> None:
        tokens = tokenize("5 # no newline at the end")
        self.assertEqual([t.kind for t in tokens], [Kind.NUMBER, Kind.EOF])


class TokenErrorTests(unittest.TestCase):
    def assert_error(self, text: str, line: int, column: int, message: str) -> None:
        with self.assertRaises(ExpressionError) as caught:
            tokenize(text)
        self.assertEqual(caught.exception.line, line)
        self.assertEqual(caught.exception.column, column)
        self.assertEqual(caught.exception.message, message)

    def test_unexpected_character(self) -> None:
        self.assert_error("1 $ 2", 1, 3, "unexpected character '$'.")
        self.assert_error("1 + 가", 1, 5, "unexpected character '가'.")

    def test_unexpected_control_character(self) -> None:
        self.assert_error("1 \x01 2", 1, 3, "unexpected control character U+0001.")
        self.assert_error("1 \x7f", 1, 3, "unexpected control character U+007F.")

    def test_dot_is_not_a_number_by_itself(self) -> None:
        self.assert_error(".5", 1, 1, "unexpected character '.'.")

    def test_missing_digit_after_point(self) -> None:
        self.assert_error("1.", 1, 2, "expected a digit after the decimal point.")
        self.assert_error("1. + 2", 1, 2, "expected a digit after the decimal point.")
        self.assert_error("1..2", 1, 2, "expected a digit after the decimal point.")

    def test_too_many_fraction_digits(self) -> None:
        self.assert_error(
            "0.1234567", 1, 9, "too many fraction digits (limit 6)."
        )

    def test_number_too_large(self) -> None:
        self.assert_error("1000000000001", 1, 1, "number is too large.")
        self.assert_error("999999999999999999999999", 1, 1, "number is too large.")
        self.assert_error("1000000000000.000001", 1, 1, "number is too large.")

    def test_leading_zeros_do_not_overflow(self) -> None:
        self.assertEqual(tokenize("000000000000000012")[0].units, 12_000_000)

    def test_error_on_second_line(self) -> None:
        self.assert_error("1 +\n2 $", 2, 3, "unexpected character '$'.")


if __name__ == "__main__":
    unittest.main()
