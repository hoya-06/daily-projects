"""The parser: token list in, syntax tree out.

The grammar is small enough to write down completely, with precedence from
lowest to highest::

    program      := statement? (SEP statement?)*
    statement    := IDENT '=' expression | expression
    expression   := additive
    additive     := multiplicative (('+' | '-') multiplicative)*
    multiplicative := unary (('*' | '/' | '%') unary)*
    unary        := ('+' | '-') unary | power
    power        := primary ('^' unary)?
    primary      := NUMBER | IDENT | '(' expression ')'

``^`` is right-associative — ``2 ^ 3 ^ 2`` is ``2 ^ (3 ^ 2)`` — and binds
tighter than a leading minus — ``-2 ^ 2`` is ``-(2 ^ 2)``. The right side
of ``^`` is a *unary*, so ``2 ^ -1`` is allowed and means ``0.5``.

The parser is precedence climbing written as one method per precedence
level. It builds a tree and never evaluates anything: a syntax error later
in the program is reported before an arithmetic error earlier in it.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Union

from .errors import ExpressionError
from .tokenizer import Kind, Token, describe


@dataclass(frozen=True)
class Number:
    """A literal, already scaled to units of 1e-6."""

    units: int


@dataclass(frozen=True)
class Variable:
    """A read of a variable."""

    name: str
    line: int
    column: int


@dataclass(frozen=True)
class Unary:
    """A prefix ``+`` or ``-``."""

    op: str
    operand: "Expression"
    line: int
    column: int


@dataclass(frozen=True)
class Binary:
    """An infix operator, with the position of the operator itself."""

    op: str
    left: "Expression"
    right: "Expression"
    line: int
    column: int


@dataclass(frozen=True)
class Assignment:
    """``name = expression``; produces no printed result."""

    name: str
    expression: "Expression"
    line: int
    column: int


@dataclass(frozen=True)
class ExpressionStatement:
    """A bare expression; its value is printed."""

    expression: "Expression"


Expression = Union[Number, Variable, Unary, Binary]
Statement = Union[Assignment, ExpressionStatement]

_OPERATOR_TEXT = {
    Kind.PLUS: "+",
    Kind.MINUS: "-",
    Kind.STAR: "*",
    Kind.SLASH: "/",
    Kind.PERCENT: "%",
    Kind.CARET: "^",
}


class Parser:
    """Recursive-descent parser over a token list."""

    def __init__(self, tokens: List[Token]) -> None:
        self.tokens = tokens
        self.pos = 0

    def _current(self) -> Token:
        return self.tokens[self.pos]

    def _advance(self) -> Token:
        token = self.tokens[self.pos]
        if token.kind != Kind.EOF:
            self.pos += 1
        return token

    def _check(self, kind: str) -> bool:
        return self._current().kind == kind

    def _unexpected(self, token: Token) -> ExpressionError:
        return ExpressionError(
            token.line, token.column, f"unexpected {describe(token)}."
        )

    def parse_program(self) -> List[Statement]:
        """Parses every statement, skipping blank lines and extra semicolons."""
        statements: List[Statement] = []
        while True:
            while self._check(Kind.SEP):
                self._advance()
            if self._check(Kind.EOF):
                break
            statements.append(self._parse_statement())
            if not self._check(Kind.SEP) and not self._check(Kind.EOF):
                raise self._unexpected(self._current())
        return statements

    def _parse_statement(self) -> Statement:
        first = self._current()
        second = self.tokens[self.pos + 1] if self.pos + 1 < len(self.tokens) else None
        if first.kind == Kind.IDENT and second is not None and second.kind == Kind.EQUALS:
            self._advance()
            self._advance()
            expression = self._parse_expression()
            return Assignment(first.text, expression, first.line, first.column)
        return ExpressionStatement(self._parse_expression())

    def _parse_expression(self) -> Expression:
        return self._parse_additive()

    def _parse_additive(self) -> Expression:
        left = self._parse_multiplicative()
        while self._check(Kind.PLUS) or self._check(Kind.MINUS):
            operator = self._advance()
            right = self._parse_multiplicative()
            left = Binary(
                _OPERATOR_TEXT[operator.kind],
                left,
                right,
                operator.line,
                operator.column,
            )
        return left

    def _parse_multiplicative(self) -> Expression:
        left = self._parse_unary()
        while (
            self._check(Kind.STAR)
            or self._check(Kind.SLASH)
            or self._check(Kind.PERCENT)
        ):
            operator = self._advance()
            right = self._parse_unary()
            left = Binary(
                _OPERATOR_TEXT[operator.kind],
                left,
                right,
                operator.line,
                operator.column,
            )
        return left

    def _parse_unary(self) -> Expression:
        if self._check(Kind.PLUS) or self._check(Kind.MINUS):
            operator = self._advance()
            operand = self._parse_unary()
            return Unary(
                _OPERATOR_TEXT[operator.kind], operand, operator.line, operator.column
            )
        return self._parse_power()

    def _parse_power(self) -> Expression:
        base = self._parse_primary()
        if self._check(Kind.CARET):
            operator = self._advance()
            exponent = self._parse_unary()
            return Binary("^", base, exponent, operator.line, operator.column)
        return base

    def _parse_primary(self) -> Expression:
        token = self._current()
        if token.kind == Kind.NUMBER:
            self._advance()
            return Number(token.units)
        if token.kind == Kind.IDENT:
            self._advance()
            return Variable(token.text, token.line, token.column)
        if token.kind == Kind.LPAREN:
            self._advance()
            expression = self._parse_expression()
            if not self._check(Kind.RPAREN):
                found = self._current()
                raise ExpressionError(
                    found.line,
                    found.column,
                    f"expected ')' but found {describe(found)}.",
                )
            self._advance()
            return expression
        raise self._unexpected(token)


def parse_program(tokens: List[Token]) -> List[Statement]:
    """Parses a token list into statements."""
    return Parser(tokens).parse_program()
