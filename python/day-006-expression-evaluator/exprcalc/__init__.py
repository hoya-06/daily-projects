"""Day 006 — exact arithmetic expression evaluator.

Public API re-exports so tests and callers can import from the package.
"""

from .errors import ExpressionError, InputError, UsageError
from .evaluator import Evaluator
from .numbers import SCALE, ArithmeticFault, format_units
from .parser import parse_program
from .tokenizer import Token, tokenize

__all__ = [
    "ArithmeticFault",
    "Evaluator",
    "ExpressionError",
    "InputError",
    "SCALE",
    "Token",
    "UsageError",
    "format_units",
    "parse_program",
    "tokenize",
]
