"""Command-line front end.

The argument parser is hand-written, like the other two versions of this day
and for the same reason: three implementations of one specification should
accept the same command line and print the same messages.

Exit status: 0 success, 2 usage error, 3 unreadable input or an expression
error (syntax or evaluation).
"""

from __future__ import annotations

import sys
from dataclasses import dataclass, field
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .errors import ExpressionError, InputError, UsageError
from .evaluator import Evaluator
from .numbers import format_units
from .parser import parse_program
from .reader import EVAL_NAME, decode_utf8, read_text
from .report import render_json, render_text
from .tokenizer import tokenize

EXIT_OK = 0
EXIT_USAGE = 2
EXIT_INPUT = 3

USAGE = """Usage: exprcalc [options] [FILE]

Evaluate arithmetic expressions and print one result per expression
statement. Statements are separated by a newline or ';', and
'name = expr' assigns a variable.

Reads the expression from FILE, from --eval EXPR, or from standard input
when FILE is omitted or is '-'.

Options:
  -e, --eval EXPR    evaluate EXPR; may be repeated, with each EXPR
                     evaluated in order
      --json         print the results and variables as JSON
  -h, --help         show this help and exit

Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
"""


@dataclass
class Options:
    """A parsed command line."""

    source: str = "-"
    evals: List[str] = field(default_factory=list)
    as_json: bool = False
    want_help: bool = False


def parse_args(argv: Sequence[str]) -> Options:
    """Turns a command line into :class:`Options`, or raises :class:`UsageError`."""
    options = Options()
    positional: List[str] = []

    index = 0
    while index < len(argv):
        argument = argv[index]
        index += 1

        if argument in ("-h", "--help"):
            options.want_help = True
        elif argument == "--json":
            options.as_json = True
        elif argument in ("-e", "--eval"):
            if index >= len(argv):
                raise UsageError(f"option '{argument}' requires a value.")
            options.evals.append(argv[index])
            index += 1
        elif argument.startswith("--eval="):
            options.evals.append(argument[len("--eval=") :])
        elif argument == "--":
            positional.extend(argv[index:])
            index = len(argv)
        elif argument == "-" or not argument.startswith("-"):
            positional.append(argument)
        else:
            raise UsageError(f"unknown option '{argument}'.")

    if len(positional) > 1:
        raise UsageError(f"expected at most one input file, got {len(positional)}.")
    if positional and options.evals:
        raise UsageError("an input file and --eval cannot be used together.")
    if positional:
        options.source = positional[0]
    return options


def load_program(
    options: Options, stdin: Optional[BinaryIO] = None
) -> tuple:
    """Returns ``(display name, text)`` for the program the options select."""
    if options.evals:
        joined = "\n".join(options.evals)
        data = joined.encode("utf-8", "surrogateescape")
        return EVAL_NAME, decode_utf8(data, EVAL_NAME)
    return read_text(options.source, stdin)


def main(
    argv: Optional[Sequence[str]] = None,
    stdin: Optional[BinaryIO] = None,
    stdout: Optional[TextIO] = None,
    stderr: Optional[TextIO] = None,
) -> int:
    """Runs the CLI and returns the process exit status."""
    args = list(sys.argv[1:] if argv is None else argv)
    out = sys.stdout if stdout is None else stdout
    err = sys.stderr if stderr is None else stderr

    try:
        options = parse_args(args)
    except UsageError as exc:
        print(f"Error: {exc}", file=err)
        print("Try 'exprcalc --help' for more information.", file=err)
        return EXIT_USAGE

    if options.want_help:
        out.write(USAGE)
        return EXIT_OK

    try:
        name, text = load_program(options, stdin if options.source == "-" else None)
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT

    try:
        statements = parse_program(tokenize(text))
        evaluator = Evaluator()
        results = evaluator.run(statements)
    except ExpressionError as exc:
        print(f"Error: {exc.describe(name)}", file=err)
        return EXIT_INPUT

    formatted = [format_units(value) for value in results]
    if options.as_json:
        variables = {
            key: format_units(value) for key, value in evaluator.variables.items()
        }
        out.write(render_json(formatted, variables))
    else:
        out.write(render_text(formatted))
    return EXIT_OK
