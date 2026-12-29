"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from editops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from editops.errors import UsageError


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
        options = parse_args(["script.edit", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.edit", True))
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
            parse_args(["a.edit", "b.edit"])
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

    def test_short_help(self) -> None:
        status, out, _ = run_cli(["-h"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_usage_error(self) -> None:
        status, out, err = run_cli(["--nope"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--nope'.\nTry 'editops --help' for more information.\n",
        )

    def test_json_stats_conflict_exit(self) -> None:
        status, out, err = run_cli(["--json", "--stats"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)

    def test_stdin_script(self) -> None:
        script = "setA kitten\nsetB sitting\ndistance\nalign\nops\ndump\n".encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(
            out,
            "3\n"
            "source: k i t t e n -\n"
            "symbol: * | | | * | >\n"
            "target: s i t t i n g\n"
            "1: replace k->s\n"
            "2: keep i\n"
            "3: keep t\n"
            "4: keep t\n"
            "5: replace e->i\n"
            "6: keep n\n"
            "7: insert g\n"
            "A: k i t t e n\n"
            "B: s i t t i n g\n"
            "costs: 1 1 1\n",
        )
        self.assertEqual(err, "")

    def test_stdin_with_dash(self) -> None:
        status, out, err = run_cli(["-"], "setA a\nsetB b\ndistance\n".encode("utf-8"))
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_file_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "script.edit")
            with open(path, "wb") as handle:
                handle.write("setA ab\nsetB ba\ndistance\ntable\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(
                out,
                "2\n"
                "0: 0 1 2\n"
                "1(a): 1 1 1\n"
                "2(b): 2 1 2\n",
            )
            self.assertEqual(err, "")

    def test_stats_and_json_from_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "s.edit")
            with open(path, "wb") as handle:
                handle.write(b"setA kitten\nsetB sitting\ndistance\n")
            status, out, err = run_cli(["--stats", path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(err, "")
            self.assertIn("lastDistance          3\n", out)
            self.assertIn("lenA                  6\n", out)
            self.assertIn("lenB                  7\n", out)
            status, out, err = run_cli([path, "--json"])
            self.assertEqual(status, EXIT_OK)
            self.assertIn('"lastDistance": 3,', out)
            self.assertIn('"runs": 1,', out)
            self.assertIn('"lenB": 7', out)

    def test_script_syntax_error_exit_and_message(self) -> None:
        status, out, err = run_cli([], b"setA a\nfrobnicate\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: unknown command 'frobnicate'.\n"
        )

    def test_runtime_error_prints_no_partial_output(self) -> None:
        script = (
            "setA a\nsetB b\ndistance\nsetA "
            + "a" * 2000
            + "\nsetB "
            + "b" * 2000
            + "\ndistance\n"
        ).encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 6, column 1: DP table needs 2001 x 2001 = 4004001 cells, "
            "exceeding the 4000000-cell limit.\n",
        )

    def test_runtime_error_after_output_produces_no_stdout(self) -> None:
        script = (
            "setA " + "a" * 199 + "\nsetB " + "b" * 10 + "\ntable\n"
        ).encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 1: table output is limited to 2000 cells "
            "(this table needs 2200).\n",
        )

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        script = (
            "setA " + "a" * 2000 + "\nsetB " + "b" * 2000 + "\ndistance\ncosts 1 2\n"
        ).encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 4, column 6: costs requires 3 arguments.\n")

    def test_bom_and_crlf(self) -> None:
        script = b"\xef\xbb\xbfsetA ab\r\nsetB a\r\ndistance\r\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_bare_cr(self) -> None:
        status, out, err = run_cli([], b"setA ab\rsetB a\rdistance\r")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_invalid_utf8_is_input_error(self) -> None:
        status, out, err = run_cli([], b"setA ab\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 8).\n"
        )

    def test_missing_file(self) -> None:
        status, out, err = run_cli(["no-such-file.edit"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("Error: cannot read 'no-such-file.edit': ", err)

    def test_directory_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            status, out, err = run_cli([folder])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("Error: cannot read '", err)

    def test_korean_sequence_output(self) -> None:
        status, out, err = run_cli([], "setA 안녕👋\nsetB 안녕-\ndistance\n".encode("utf-8"))
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_nul_in_sequence_is_preserved(self) -> None:
        status, out, err = run_cli([], b"setA a\x00b\nsetB a\x00c\ndistance\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_blank_and_comment_only_script(self) -> None:
        status, out, err = run_cli([], b"# only a comment\n\n   \n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "")
        self.assertEqual(err, "")

    def test_double_dash_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "--stats")
            with open(path, "wb") as handle:
                handle.write(b"setA ab\nsetB a\ndistance\n")
            status, out, err = run_cli(["--", path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "1\n")
            self.assertEqual(err, "")

    def test_error_message_names_the_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "bad.edit")
            with open(path, "wb") as handle:
                handle.write("setA ab\ndistance extra\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_ERROR)
            self.assertEqual(out, "")
            self.assertIn(f"Error: {path}: line 2, column 10: unexpected argument 'extra'.\n", err)


if __name__ == "__main__":
    unittest.main()
