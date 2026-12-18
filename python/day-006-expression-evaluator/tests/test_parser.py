"""Tests for the parser: grammar, precedence and syntax errors."""

from __future__ import annotations

import unittest

from exprcalc.errors import ExpressionError
from exprcalc.evaluator import Evaluator
from exprcalc.numbers import SCALE
from exprcalc.parser import (
    Assignment,
    Binary,
    ExpressionStatement,
    Number,
    Unary,
    Variable,
    parse_program,
)
from exprcalc.tokenizer import tokenize


def parse(text: str):
    return parse_program(tokenize(text))


def value_of(text: str) -> list:
    statements = parse(text)
    return Evaluator().run(statements)


class StructureTests(unittest.TestCase):
    def test_empty_program(self) -> None:
        self.assertEqual(parse(""), [])
        self.assertEqual(parse("  \n ; \r\n ; "), [])

    def test_number_statement(self) -> None:
        statements = parse("42")
        self.assertEqual(len(statements), 1)
        self.assertIsInstance(statements[0], ExpressionStatement)
        self.assertEqual(statements[0].expression, Number(42 * SCALE))

    def test_assignment(self) -> None:
        statements = parse("total = 1 + 2")
        self.assertIsInstance(statements[0], Assignment)
        self.assertEqual(statements[0].name, "total")
        self.assertEqual((statements[0].line, statements[0].column), (1, 1))

    def test_precedence_shape(self) -> None:
        tree = parse("1 + 2 * 3")[0].expression
        self.assertIsInstance(tree, Binary)
        self.assertEqual(tree.op, "+")
        self.assertEqual(tree.right.op, "*")

    def test_parentheses_change_shape(self) -> None:
        tree = parse("(1 + 2) * 3")[0].expression
        self.assertEqual(tree.op, "*")
        self.assertEqual(tree.left.op, "+")

    def test_unary_binds_looser_than_power(self) -> None:
        tree = parse("-2 ^ 2")[0].expression
        self.assertIsInstance(tree, Unary)
        self.assertEqual(tree.op, "-")
        self.assertIsInstance(tree.operand, Binary)
        self.assertEqual(tree.operand.op, "^")

    def test_power_is_right_associative(self) -> None:
        tree = parse("2 ^ 3 ^ 2")[0].expression
        self.assertEqual(tree.op, "^")
        self.assertIsInstance(tree.right, Binary)
        self.assertEqual(tree.right.op, "^")
        self.assertIsInstance(tree.left, Number)

    def test_power_right_side_takes_unary(self) -> None:
        tree = parse("2 ^ -3")[0].expression
        self.assertEqual(tree.op, "^")
        self.assertIsInstance(tree.right, Unary)

    def test_variable_node_position(self) -> None:
        tree = parse("1 + x")[0].expression
        self.assertIsInstance(tree.right, Variable)
        self.assertEqual((tree.right.line, tree.right.column), (1, 5))

    def test_operator_position(self) -> None:
        tree = parse("1  +  2")[0].expression
        self.assertEqual((tree.line, tree.column), (1, 4))

    def test_multiple_statements_and_separators(self) -> None:
        self.assertEqual(len(parse("1; 2\n3 ;\n; 4")), 4)

    def test_assignment_only_at_statement_start(self) -> None:
        statements = parse("x = 1; x = x + 1")
        self.assertTrue(all(isinstance(s, Assignment) for s in statements))

    def test_variable_not_followed_by_equals_is_an_expression(self) -> None:
        statements = parse("x")
        self.assertIsInstance(statements[0], ExpressionStatement)
        self.assertIsInstance(statements[0].expression, Variable)


class PrecedenceValueTests(unittest.TestCase):
    def test_arithmetic(self) -> None:
        self.assertEqual(value_of("1 + 2 * 3"), [7 * SCALE])
        self.assertEqual(value_of("(1 + 2) * 3"), [9 * SCALE])
        self.assertEqual(value_of("10 - 4 - 3"), [3 * SCALE])
        self.assertEqual(value_of("20 / 5 / 2"), [2 * SCALE])
        self.assertEqual(value_of("17 % 5"), [2 * SCALE])

    def test_unary(self) -> None:
        self.assertEqual(value_of("--3"), [3 * SCALE])
        self.assertEqual(value_of("-+-4"), [4 * SCALE])
        self.assertEqual(value_of("2 * -3"), [-6 * SCALE])
        self.assertEqual(value_of("-2 ^ 2"), [-4 * SCALE])
        self.assertEqual(value_of("(-2) ^ 2"), [4 * SCALE])
        self.assertEqual(value_of("2 ^ 3 ^ 2"), [512 * SCALE])

    def test_decimals(self) -> None:
        self.assertEqual(value_of("1.5 + 2.25"), [3_750_000])


class SyntaxErrorTests(unittest.TestCase):
    def assert_error(self, text: str, line: int, column: int, message: str) -> None:
        with self.assertRaises(ExpressionError) as caught:
            parse(text)
        self.assertEqual(caught.exception.line, line)
        self.assertEqual(caught.exception.column, column)
        self.assertEqual(caught.exception.message, message)

    def test_missing_operand(self) -> None:
        self.assert_error("1 +", 1, 4, "unexpected end of input.")
        self.assert_error("1 + * 2", 1, 5, "unexpected '*'.")
        self.assert_error("* 2", 1, 1, "unexpected '*'.")
        self.assert_error("()", 1, 2, "unexpected ')'.")

    def test_missing_closing_parenthesis(self) -> None:
        self.assert_error("(1 + 2", 1, 7, "expected ')' but found end of input.")
        self.assert_error("(1 + 2 *", 1, 9, "unexpected end of input.")
        self.assert_error("(1 + 2 3)", 1, 8, "expected ')' but found number '3'.")

    def test_two_expressions_without_separator(self) -> None:
        self.assert_error("1 2", 1, 3, "unexpected number '2'.")
        self.assert_error("(1) (2)", 1, 5, "unexpected '('.")
        self.assert_error("2x", 1, 2, "unexpected identifier 'x'.")

    def test_assignment_errors(self) -> None:
        self.assert_error("= 5", 1, 1, "unexpected '='.")
        self.assert_error("x =", 1, 4, "unexpected end of input.")
        self.assert_error("1 = 2", 1, 3, "unexpected '='.")
        self.assert_error("x = y = 2", 1, 7, "unexpected '='.")

    def test_unbalanced_parenthesis(self) -> None:
        self.assert_error("1 + 2)", 1, 6, "unexpected ')'.")

    def test_newline_ends_expression(self) -> None:
        self.assert_error("1 +\n2", 1, 4, "unexpected end of statement.")
        self.assert_error("(1 +\n2)", 1, 5, "unexpected end of statement.")
        self.assert_error("1\n* 2", 2, 1, "unexpected '*'.")

    def test_error_position_on_later_line(self) -> None:
        self.assert_error("1 + 2\n3 * )", 2, 5, "unexpected ')'.")


if __name__ == "__main__":
    unittest.main()
