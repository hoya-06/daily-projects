"""Command-line front end.

The argument parser is hand-written, like the other two versions of this day
and for the same reason: three implementations of one specification should
accept the same command line and print the same messages.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass, field
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .config import merge
from .errors import (
    InputError,
    QueryLookupError,
    QuerySyntaxError,
    UsageError,
)
from .parser import parse_document
from .query import check_query, resolve
from .reader import read_text
from .report import render_json, render_text, render_value
from .summary import summarize

EXIT_OK = 0
EXIT_USAGE = 2
EXIT_INPUT = 3

USAGE = """Usage: iniconf [options] [FILE]

Read one or more INI configuration files and report a summary of the sections
and keys they define, or print one value selected with --get.

Reads standard input when FILE is omitted or is '-'.

Options:
  -g, --get QUERY    print the value of a key instead of the summary; QUERY is
                     'key' for the global section or 'section.key'
  -o, --override FILE
                     read FILE after the main file; a key it defines replaces
                     the earlier value (repeatable)
      --json         print the summary as JSON; with --get, print the value as
                     JSON
  -h, --help         show this help and exit

Exit status: 0 success, 2 usage or query error, 3 unreadable or invalid input.
"""


@dataclass
class Options:
    """A parsed command line."""

    source: str = "-"
    overrides: List[str] = field(default_factory=list)
    query: Optional[str] = None
    as_json: bool = False
    want_help: bool = False

    def layers(self) -> List[str]:
        """The files to read, the main one first and then the overrides."""
        return [self.source] + list(self.overrides)


def add_override(options: Options, name: str) -> None:
    """Records an override file, refusing standard input a second time."""
    if name == "-":
        raise UsageError("standard input cannot be used as an override file.")
    options.overrides.append(name)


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
        elif argument in ("-g", "--get"):
            if index >= len(argv):
                raise UsageError(f"option '{argument}' requires a value.")
            options.query = argv[index]
            index += 1
            check_query(options.query)
        elif argument.startswith("--get="):
            options.query = argument[len("--get=") :]
            check_query(options.query)
        elif argument in ("-o", "--override"):
            if index >= len(argv):
                raise UsageError(f"option '{argument}' requires a value.")
            add_override(options, argv[index])
            index += 1
        elif argument.startswith("--override="):
            add_override(options, argument[len("--override=") :])
        elif argument == "--":
            positional.extend(argv[index:])
            index = len(argv)
        elif argument == "-" or not argument.startswith("-"):
            positional.append(argument)
        else:
            raise UsageError(f"unknown option '{argument}'.")

    if len(positional) > 1:
        raise UsageError(f"expected at most one input file, got {len(positional)}.")
    if positional:
        options.source = positional[0]
    return options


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
        print("Try 'iniconf --help' for more information.", file=err)
        return EXIT_USAGE

    if options.want_help:
        out.write(USAGE)
        return EXIT_OK

    try:
        documents = []
        for source in options.layers():
            name, text = read_text(source, stdin if source == "-" else None)
            documents.append(parse_document(text, name))
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT

    config = merge(documents)

    if options.query is not None:
        try:
            value = resolve(config, options.query)
        except QueryLookupError as exc:
            print(f"Error: {exc}", file=err)
            return EXIT_USAGE
        out.write(render_value(value, options.as_json))
        return EXIT_OK

    summary = summarize(config)
    out.write(render_json(summary) if options.as_json else render_text(summary))
    return EXIT_OK
