"""Walking the syntax tree and computing values.

Statements run in order in one shared environment, so a variable assigned on
one line is visible on the next. An assignment stores its value and prints
nothing; an expression statement produces one result.

Errors carry the position of the token that caused them: an undefined
variable is reported at the identifier, an overflow or division by zero at
the operator.
"""

from __future__ import annotations

from typing import Dict, List

from . import numbers
from .errors import ExpressionError
from .numbers import ArithmeticFault
from .parser import (
    Assignment,
    Binary,
    Expression,
    ExpressionStatement,
    Number,
    Statement,
    Unary,
    Variable,
)


class Evaluator:
    """Evaluates statements, keeping the variables they assign."""

    def __init__(self) -> None:
        self.variables: Dict[str, int] = {}

    def run(self, statements: List[Statement]) -> List[int]:
        """Runs every statement and returns the values of expression statements."""
        results: List[int] = []
        for statement in statements:
            if isinstance(statement, Assignment):
                self.variables[statement.name] = self._evaluate(statement.expression)
            else:
                results.append(self._evaluate(statement.expression))
        return results

    def _evaluate(self, node: Expression) -> int:
        if isinstance(node, Number):
            return node.units
        if isinstance(node, Variable):
            if node.name not in self.variables:
                raise ExpressionError(
                    node.line, node.column, f"undefined variable '{node.name}'."
                )
            return self.variables[node.name]
        if isinstance(node, Unary):
            value = self._evaluate(node.operand)
            if node.op == "+":
                return value
            try:
                return numbers.negate(value)
            except ArithmeticFault as exc:
                raise self._fault(node, exc) from None
        if isinstance(node, Binary):
            left = self._evaluate(node.left)
            right = self._evaluate(node.right)
            try:
                if node.op == "+":
                    return numbers.add(left, right)
                if node.op == "-":
                    return numbers.subtract(left, right)
                if node.op == "*":
                    return numbers.multiply(left, right)
                if node.op == "/":
                    return numbers.divide(left, right)
                if node.op == "%":
                    return numbers.modulo(left, right)
                return numbers.power(left, right)
            except ArithmeticFault as exc:
                raise self._fault(node, exc) from None
        raise ExpressionError(1, 1, "internal error: unknown expression node.")  # pragma: no cover

    @staticmethod
    def _fault(node: Expression, fault: ArithmeticFault) -> ExpressionError:
        return ExpressionError(node.line, node.column, str(fault))  # type: ignore[union-attr]
