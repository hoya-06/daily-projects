"""Command-line front end.

The parser is hand-written rather than built on :mod:`argparse` on purpose:
the Java and C versions have to hand-write theirs, and an identical command
line with identical messages is the point of a day that ships three
implementations of one specification.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .analysis import analyze
from .errors import InputError, UsageError
from .reader import read_text
from .report import render_json, render_text

EXIT_OK = 0
EXIT_USAGE = 2
EXIT_INPUT = 3

DEFAULT_TOP = 10

USAGE = """Usage: textstats [options] [FILE]

Count lines, words, characters, bytes and sentences in a UTF-8 text file or on
standard input, and list its most frequent words.

Reads standard input when FILE is omitted or is '-'.

Options:
  -n, --top N        how many words to list (default: 10)
  -i, --ignore-case  count words case-insensitively
      --json         print the report as JSON
  -h, --help         show this help and exit

Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
"""


@dataclass(frozen=True)
class Options:
    """A parsed command line."""

    source: str
    top: int
    ignore_case: bool
    as_json: bool
    want_help: bool


def parse_top(raw: str) -> int:
    """Parse the value of ``--top``."""
    text = raw.strip()
    if not text.isdecimal():
        raise UsageError(f"'{raw}' is not a positive whole number.")
    value = int(text)
    if value < 1:
        raise UsageError("--top must be at least 1.")
    return value


def parse_args(argv: Sequence[str]) -> Options:
    """Turn a command line into :class:`Options`, or raise :class:`UsageError`."""
    top = DEFAULT_TOP
    ignore_case = False
    as_json = False
    want_help = False
    positional: List[str] = []

    index = 0
    while index < len(argv):
        arg = argv[index]
        index += 1

        if arg in ("-h", "--help"):
            want_help = True
        elif arg == "--json":
            as_json = True
        elif arg in ("-i", "--ignore-case"):
            ignore_case = True
        elif arg in ("-n", "--top"):
            if index >= len(argv):
                raise UsageError(f"option '{arg}' requires a value.")
            top = parse_top(argv[index])
            index += 1
        elif arg.startswith("--top="):
            top = parse_top(arg[len("--top=") :])
        elif arg == "--":
            positional.extend(argv[index:])
            index = len(argv)
        elif arg == "-" or not arg.startswith("-"):
            positional.append(arg)
        else:
            raise UsageError(f"unknown option '{arg}'.")

    if len(positional) > 1:
        raise UsageError(
            f"expected at most one input file, got {len(positional)}."
        )

    return Options(
        source=positional[0] if positional else "-",
        top=top,
        ignore_case=ignore_case,
        as_json=as_json,
        want_help=want_help,
    )


def main(
    argv: Optional[Sequence[str]] = None,
    stdin: Optional[BinaryIO] = None,
    stdout: Optional[TextIO] = None,
    stderr: Optional[TextIO] = None,
) -> int:
    """Run the CLI and return the process exit status."""
    args = list(sys.argv[1:] if argv is None else argv)
    out = sys.stdout if stdout is None else stdout
    err = sys.stderr if stderr is None else stderr

    try:
        options = parse_args(args)
    except UsageError as exc:
        print(f"Error: {exc}", file=err)
        print("Try 'textstats --help' for more information.", file=err)
        return EXIT_USAGE

    if options.want_help:
        out.write(USAGE)
        return EXIT_OK

    try:
        source, text = read_text(options.source, stdin)
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT

    analysis = analyze(
        source=source, text=text, top=options.top, ignore_case=options.ignore_case
    )
    out.write(render_json(analysis) if options.as_json else render_text(analysis))
    return EXIT_OK
