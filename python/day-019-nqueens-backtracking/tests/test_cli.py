"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import json
import os
import tempfile
import unittest

from nqueensops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from nqueensops.errors import UsageError


def run_cli(args, stdin_bytes=b""):
    out = io.StringIO()
    err = io.StringIO()
    status = main(args, stdin=io.BytesIO(stdin_bytes), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class ParseArgsTests(unittest.TestCase):
    def test_defaults(self) -> None:
        options = parse_args([])
        self.assertEqual(options.file, "-")
        self.assertFalse(options.as_json)
        self.assertFalse(options.as_stats)
        self.assertFalse(options.want_help)

    def test_json_and_stats_flags(self) -> None:
        self.assertTrue(parse_args(["--json"]).as_json)
        self.assertTrue(parse_args(["--stats"]).as_stats)

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.nq", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.nq", True))
        options = parse_args(["--", "--stats"])
        self.assertEqual(options.file, "--stats")
        self.assertFalse(options.as_stats)

    def test_dash_means_stdin(self) -> None:
        self.assertEqual(parse_args(["-"]).file, "-")

    def test_help_skips_file_count_validation(self) -> None:
        options = parse_args(["a", "b", "--help"])
        self.assertTrue(options.want_help)

    def test_unknown_option_raises_even_with_help(self) -> None:
        with self.assertRaises(UsageError):
            parse_args(["--help", "--bogus"])

    def test_unknown_option(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--bogus"])
        self.assertEqual(str(caught.exception), "unknown option '--bogus'.")

    def test_short_unknown_option(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["-v"])
        self.assertEqual(str(caught.exception), "unknown option '-v'.")

    def test_too_many_files(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["a.nq", "b.nq"])
        self.assertEqual(str(caught.exception), "expected at most one input file, got 2.")

    def test_json_and_stats_conflict(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--json", "--stats"])
        self.assertEqual(
            str(caught.exception),
            "options '--json' and '--stats' cannot be used together.",
        )


class RunTests(unittest.TestCase):
    def test_help(self) -> None:
        status, out, err = run_cli(["--help"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_short(self) -> None:
        status, out, err = run_cli(["-h"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_usage_error(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\n"
            "Try 'nqueensops --help' for more information.\n",
        )

    def test_stdin_run(self) -> None:
        status, out, err = run_cli([], b"size 4\nsolve\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(
            out, "[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n"
        )
        self.assertEqual(err, "")

    def test_stdin_dash(self) -> None:
        status, out, err = run_cli(["-"], b"size 4\ncount\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "2\n")

    def test_stats_and_json(self) -> None:
        status, out, err = run_cli(["--stats"], b"size 4\nsolve\n")
        self.assertEqual(status, EXIT_OK)
        self.assertTrue(out.startswith("operations            2\n"))
        self.assertIn("solves                1\n", out)
        self.assertIn("lastSolution          [1, 3, 0, 2]\n", out)

        status, out, err = run_cli(["--json"], b"size 4\nsolve\n")
        self.assertEqual(status, EXIT_OK)
        data = json.loads(out)
        self.assertEqual(data["lastSolution"], [1, 3, 0, 2])
        self.assertEqual(data["operations"], 2)

    def test_empty_stdin(self) -> None:
        status, out, err = run_cli([])
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_script_error(self) -> None:
        status, out, err = run_cli([], b"size 4\nsolve\nplace 9 0\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 1: "
            "position (9, 0) is outside the 4 x 4 board.\n",
        )

    def test_syntax_error(self) -> None:
        status, out, err = run_cli([], b"size 17\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err, "Error: <stdin>: line 1, column 6: invalid size '17': exceeds 16.\n"
        )

    def test_invalid_utf8(self) -> None:
        status, out, err = run_cli([], b"size 4\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 7).\n")

    def test_bom_and_crlf(self) -> None:
        status, out, err = run_cli([], b"\xef\xbb\xbfsize 4\r\ncount\r\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "2\n")

    def test_missing_file(self) -> None:
        status, out, err = run_cli(["/nonexistent/definitely-missing.nq"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith("Error: cannot read '/nonexistent/definitely-missing.nq': "))
        self.assertTrue(err.endswith("\n"))

    def test_file_run(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "script.nq")
            with open(path, "wb") as handle:
                handle.write("size 5\nsolve\ncount\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out.splitlines()[0], "[0, 2, 4, 1, 3]")
            self.assertEqual(out.splitlines()[-1], "10")

    def test_file_error_names_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "bad.nq")
            with open(path, "wb") as handle:
                handle.write(b"size 4\nbogus\n")
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_ERROR)
            self.assertEqual(err, f"Error: {path}: line 2, column 1: unknown command 'bogus'.\n")

    def test_directory_as_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            status, out, err = run_cli([folder])
            self.assertEqual(status, EXIT_INPUT)
            self.assertTrue(err.startswith(f"Error: cannot read '{folder}': "))

    def test_help_beats_conflict_and_files(self) -> None:
        status, out, err = run_cli(["a", "b", "--json", "--stats", "--help"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_stats_of_empty_script(self) -> None:
        status, out, err = run_cli(["--stats"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(
            out,
            "operations            0\n"
            "solves                0\n"
            "counts                0\n"
            "lists                 0\n"
            "nodesVisited          0\n"
            "placements            0\n"
            "backtracks            0\n"
            "constraintChecks      0\n"
            "solutionsFound        0\n"
            "boardSize             8\n"
            "fixedQueens           0\n"
            "lastSolution          -\n",
        )


if __name__ == "__main__":
    unittest.main()
