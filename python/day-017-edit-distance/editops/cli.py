"""Command-line front end.

The argument parser is hand-written, like the other two versions of this day
and for the same reason: three implementations of one specification should
accept the same command line and print the same messages.

Exit status: 0 success, 2 usage error or script error, 3 unreadable script
or invalid UTF-8.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from typing import BinaryIO, List, Optional, Sequence, TextIO

from .engine import execute
from .errors import InputError, ScriptError, UsageError
from .report import render_json, render_stats
from .script import parse_script, read_script

EXIT_OK = 0
EXIT_ERROR = 2
EXIT_INPUT = 3

USAGE = """Usage: editops [options] [FILE]

Run a Levenshtein edit-distance and sequence-alignment operation script.
Sequences A (source) and B (target) are Unicode code-point sequences; every
DP command builds the full bottom-up 2-D table dp[i][j] (0 <= i <= m,
0 <= j <= n) explicitly in memory and backtracks with a diagonal-first,
then delete, then insert tie-break.
FILE may be '-' or omitted for standard input.

Options:
      --stats         print a statistics summary instead of operation output
      --json          print the statistics as JSON instead of operation output
  -h, --help          show this help and exit

Commands: setA [STR], setB [STR], clearA, clearB, costs INS DEL SUB,
distance, align, ops, table, dump, clear.
align prints source/symbol/target rows (| keep, * replace, < delete, > insert,
- gap); ops prints one numbered script line per alignment column.
Lines whose first non-blank character is '#' are comments.

Exit status: 0 success, 2 usage or script error, 3 unreadable or invalid input.
"""


@dataclass
class Options:
    """A parsed command line."""

    file: str = "-"
    as_json: bool = False
    as_stats: bool = False
    want_help: bool = False


def parse_args(argv: Sequence[str]) -> Options:
    """Turns a command line into :class:`Options`, or raises :class:`UsageError`."""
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
        elif argument == "--":
            positional.extend(argv[index:])
            index = len(argv)
        elif argument == "-" or not argument.startswith("-"):
            positional.append(argument)
        else:
            raise UsageError(f"unknown option '{argument}'.")

    if want_help:
        return Options(as_json=as_json, as_stats=as_stats, want_help=True)

    if len(positional) > 1:
        raise UsageError(f"expected at most one input file, got {len(positional)}.")
    if as_json and as_stats:
        raise UsageError("options '--json' and '--stats' cannot be used together.")
    return Options(
        file=positional[0] if positional else "-",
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
        print("Try 'editops --help' for more information.", file=err)
        return EXIT_ERROR

    if options.want_help:
        out.write(USAGE)
        return EXIT_OK

    stream = sys.stdin.buffer if stdin is None else stdin
    try:
        source = read_script(options.file, stream)
        ops = parse_script(source)
        result = execute(ops)
    except InputError as exc:
        print(f"Error: {exc}", file=err)
        return EXIT_INPUT
    except ScriptError as exc:
        print(
            f"Error: {source.name}: line {exc.line}, column {exc.column}: {exc.message}",
            file=err,
        )
        return EXIT_ERROR

    if options.as_json:
        out.write(render_json(result))
    elif options.as_stats:
        out.write(render_stats(result))
    else:
        out.write(result.output)
    return EXIT_OK
