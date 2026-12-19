"""Command-line front end.

The argument parser is hand-written, like the other two versions of this day
and for the same reason: three implementations of one specification should
accept the same command line and print the same messages.

Exit status: 0 no differences, 1 differences found, 2 usage error,
3 unreadable input, invalid UTF-8, or inputs too large to compare.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .diffgen import build_summary
from .errors import InputError, UsageError
from .lcs import build_script
from .reader import read_text_file
from .report import render_diff, render_json, render_stats

EXIT_SAME = 0
EXIT_DIFF = 1
EXIT_USAGE = 2
EXIT_INPUT = 3

#: Largest accepted ``--context`` value. Beyond this a value is nonsense and
#: the error message stays the same as for any other invalid value.
MAX_CONTEXT = 1_000_000

USAGE = """Usage: unidiff [options] OLD NEW

Compare OLD and NEW line by line and print a unified diff, a summary
(--stats) or a JSON report (--json). A file may be '-' for standard input;
at most one of OLD and NEW may be '-'.

Options:
  -U, --context N    show N lines of context around each change
                     (default 3; N is a non-negative integer)
      --json         print the report as JSON instead of a diff
      --stats        print a difference summary instead of a diff
  -h, --help         show this help and exit

Exit status: 0 no differences, 1 differences found, 2 usage error,
3 unreadable or invalid input.
"""


@dataclass
class Options:
    """A parsed command line."""

    files: List[str]
    context: int = 3
    as_json: bool = False
    as_stats: bool = False
    want_help: bool = False


def parse_context(value: str) -> int:
    """Parses a context length, or raises :class:`UsageError`."""
    if not value or any(char not in "0123456789" for char in value):
        raise UsageError(
            f"invalid context length '{value}': expected a non-negative integer."
        )
    number = int(value)
    if number > MAX_CONTEXT:
        raise UsageError(
            f"invalid context length '{value}': expected a non-negative integer."
        )
    return number


def parse_args(argv: Sequence[str]) -> Options:
    """Turns a command line into :class:`Options`, or raises :class:`UsageError`."""
    context = 3
    as_json = False
    as_stats = False
    want_help = False
    positional: List[str] = []

    index = 0
    while index < len(argv):
        argument = argv[index]
        index += 1

        if argument in ("-h", "--help"):
            want_help = True
        elif argument == "--json":
            as_json = True
        elif argument == "--stats":
            as_stats = True
        elif argument in ("-U", "--context"):
            if index >= len(argv):
                raise UsageError(f"option '{argument}' requires a value.")
            context = parse_context(argv[index])
            index += 1
        elif argument.startswith("--context="):
            context = parse_context(argument[len("--context=") :])
        elif argument == "--":
            positional.extend(argv[index:])
            index = len(argv)
        elif argument == "-" or not argument.startswith("-"):
            positional.append(argument)
        else:
            raise UsageError(f"unknown option '{argument}'.")

    if want_help:
        return Options(
            files=positional,
            context=context,
            as_json=as_json,
            as_stats=as_stats,
            want_help=True,
        )

    if len(positional) != 2:
        raise UsageError(f"expected two input files, got {len(positional)}.")
    if positional[0] == "-" and positional[1] == "-":
        raise UsageError("only one input may be read from standard input.")
    if as_json and as_stats:
        raise UsageError("options '--json' and '--stats' cannot be used together.")
    return Options(
        files=positional,
        context=context,
        as_json=as_json,
        as_stats=as_stats,
        want_help=False,
    )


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
        print("Try 'unidiff --help' for more information.", file=err)
        return EXIT_USAGE

    if options.want_help:
        out.write(USAGE)
        return EXIT_SAME

    stream = sys.stdin.buffer if stdin is None else stdin
    try:
        old = read_text_file(options.files[0], stream)
        new = read_text_file(options.files[1], stream)
        ops = build_script(old.lines, new.lines)
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT

    summary = build_summary(old, new, ops, options.context)
    if options.as_json:
        out.write(render_json(summary))
    elif options.as_stats:
        out.write(render_stats(summary))
    else:
        out.write(render_diff(summary, ops))
    return EXIT_SAME if summary.identical else EXIT_DIFF
