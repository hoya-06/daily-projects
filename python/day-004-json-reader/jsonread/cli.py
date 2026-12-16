"""Command-line front end.

The argument parser is hand-written, like the other two versions of this day
and for the same reason: three implementations of one specification should
accept the same command line and print the same messages.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .errors import InputError, PathLookupError, PathSyntaxError, UsageError
from .parser import parse_json
from .path import Segment, lookup, parse_path
from .reader import read_text
from .report import (
    render_selected,
    render_summary_json,
    render_summary_text,
)
from .summary import summarize

EXIT_OK = 0
EXIT_USAGE = 2
EXIT_INPUT = 3

USAGE = """Usage: jsonread [options] [FILE]

Read a JSON document and report a summary of its tree, or print one value
selected with --path.

Reads standard input when FILE is omitted or is '-'.

Options:
  -p, --path QUERY   print the value at a dotted path such as user.name,
                     items[0].price or [2] instead of the summary
      --json         print the summary as JSON; with --path, print the selected
                     value as compact JSON
  -h, --help         show this help and exit

Exit status: 0 success, 2 usage or path error, 3 unreadable or invalid input.
"""


@dataclass(frozen=True)
class Options:
    """A parsed command line."""

    source: str
    path_text: Optional[str]
    path_segments: Optional[List[Segment]]
    as_json: bool
    want_help: bool


def parse_args(argv: Sequence[str]) -> Options:
    """Turns a command line into :class:`Options`, or raises :class:`UsageError`."""
    path_text: Optional[str] = None
    path_segments: Optional[List[Segment]] = None
    as_json = False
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
        elif argument in ("-p", "--path"):
            if index >= len(argv):
                raise UsageError(f"option '{argument}' requires a value.")
            path_text = argv[index]
            path_segments = parse_path(path_text)
            index += 1
        elif argument.startswith("--path="):
            path_text = argument[len("--path=") :]
            path_segments = parse_path(path_text)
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
        path_text=path_text,
        path_segments=path_segments,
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
        print("Try 'jsonread --help' for more information.", file=err)
        return EXIT_USAGE

    if options.want_help:
        out.write(USAGE)
        return EXIT_OK

    try:
        name, text = read_text(options.source, stdin)
        root = parse_json(text)
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT

    try:
        if options.path_segments is not None and options.path_text is not None:
            selected = lookup(root, options.path_segments, options.path_text)
            out.write(render_selected(selected, options.as_json))
        else:
            summary = summarize(root, name)
            out.write(
                render_summary_json(summary)
                if options.as_json
                else render_summary_text(summary)
            )
    except PathLookupError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_USAGE

    return EXIT_OK
