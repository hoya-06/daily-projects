"""Command-line front end.

The argument parser is hand-written, like the other two versions of this day
and for the same reason: three implementations of one specification should
accept the same command line and print the same messages, and a library parser
in one language and a hand-written one in another would drift apart.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .errors import InputError, UsageError
from .parser import parse_csv
from .profile import profile_table
from .reader import read_text
from .report import render_json, render_text

EXIT_OK = 0
EXIT_USAGE = 2
EXIT_INPUT = 3

DEFAULT_DELIMITER = ","

#: Delimiters that are easier to name than to type.
DELIMITER_NAMES = {
    "tab": "\t",
    "\\t": "\t",
    "comma": ",",
    "semicolon": ";",
    "pipe": "|",
}

USAGE = """Usage: csvagg [options] [FILE]

Parse a CSV file or standard input and profile its columns: the type of each
column, how many values it has, how many are empty and how many are distinct —
and with --stats its minimum, maximum, sum and mean.

Reads standard input when FILE is omitted or is '-'. The first record is the
header, and every other record must have the same number of fields.

Options:
  -d, --delimiter C  field delimiter: one character, or one of tab, comma,
                     semicolon, pipe (default: ,)
  -s, --stats        add numeric aggregates (min, max, sum, mean)
      --json         print the report as JSON
  -h, --help         show this help and exit

Exit status: 0 success, 2 usage error, 3 unreadable or invalid input.
"""


@dataclass(frozen=True)
class Options:
    """A parsed command line."""

    source: str
    delimiter: str
    include_stats: bool
    as_json: bool
    want_help: bool


def parse_delimiter(raw: str) -> str:
    """Turns the value of ``--delimiter`` into one character."""
    named = DELIMITER_NAMES.get(raw.lower())
    if named is not None:
        return named
    if len(raw) != 1:
        raise UsageError(f"delimiter must be exactly one character, got '{raw}'.")
    if not " " <= raw <= "~":
        raise UsageError("delimiter must be a printable ASCII character.")
    if raw == '"':
        raise UsageError("the delimiter cannot be a double quote.")
    return raw


def parse_args(argv: Sequence[str]) -> Options:
    """Turns a command line into :class:`Options`, or raises :class:`UsageError`."""
    delimiter = DEFAULT_DELIMITER
    include_stats = False
    as_json = False
    want_help = False
    positional: List[str] = []

    index = 0
    while index < len(argv):
        argument = argv[index]
        index += 1

        if argument in ("-h", "--help"):
            want_help = True
        elif argument in ("-s", "--stats"):
            include_stats = True
        elif argument == "--json":
            as_json = True
        elif argument in ("-d", "--delimiter"):
            if index >= len(argv):
                raise UsageError(f"option '{argument}' requires a value.")
            delimiter = parse_delimiter(argv[index])
            index += 1
        elif argument.startswith("--delimiter="):
            delimiter = parse_delimiter(argument[len("--delimiter=") :])
        elif argument == "--":
            positional.extend(argv[index:])
            index = len(argv)
        elif argument == "-" or not argument.startswith("-"):
            positional.append(argument)
        else:
            raise UsageError(f"unknown option '{argument}'.")

    if len(positional) > 1:
        raise UsageError(f"expected at most one input file, got {len(positional)}.")

    return Options(
        source=positional[0] if positional else "-",
        delimiter=delimiter,
        include_stats=include_stats,
        as_json=as_json,
        want_help=want_help,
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
        print("Try 'csvagg --help' for more information.", file=err)
        return EXIT_USAGE

    if options.want_help:
        out.write(USAGE)
        return EXIT_OK

    try:
        name, text = read_text(options.source, stdin)
        table = parse_csv(text, options.delimiter)
        profile = profile_table(table, name, options.delimiter, options.include_stats)
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT

    out.write(render_json(profile) if options.as_json else render_text(profile))
    return EXIT_OK
