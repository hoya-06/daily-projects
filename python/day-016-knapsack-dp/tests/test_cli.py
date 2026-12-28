"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from knapops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from knapops.errors import UsageError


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
        options = parse_args(["script.knap", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.knap", True))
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
            parse_args(["a.knap", "b.knap"])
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
            "Error: unknown option '--nope'.\nTry 'knapops --help' for more information.\n",
        )

    def test_json_stats_conflict_exit(self) -> None:
        status, out, err = run_cli(["--json", "--stats"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)

    def test_stdin_script(self) -> None:
        script = b"add a 2 3\nadd b 3 4\nsolve 5\nitems\nsize\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(
            out,
            "[a, b] = 7 (weight=5/5)\n"
            "[a(w=2, v=3), b(w=3, v=4)]\n"
            "2\n",
        )
        self.assertEqual(err, "")

    def test_stdin_with_dash(self) -> None:
        status, out, err = run_cli(["-"], b"empty\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "true\n")
        self.assertEqual(err, "")

    def test_file_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "script.knap")
            with open(path, "wb") as handle:
                handle.write("add apple 2 3\nadd pear 3 5\nsolve 4\ntable 2\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(
                out,
                "[pear] = 5 (weight=3/4)\n"
                "0: 0 0 0\n"
                "1(apple): 0 0 3\n"
                "2(pear): 0 0 3\n",
            )
            self.assertEqual(err, "")

    def test_stats_and_json_from_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "s.knap")
            with open(path, "wb") as handle:
                handle.write(b"add a 1 2\nsolve 1\n")
            status, out, err = run_cli(["--stats", path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(err, "")
            self.assertIn("lastChosen            [a]\n", out)
            self.assertIn("lastValue             2\n", out)
            status, out, err = run_cli([path, "--json"])
            self.assertEqual(status, EXIT_OK)
            self.assertIn('"lastChosen": ["a"]', out)
            self.assertIn('"lastCapacity": 1', out)

    def test_script_error_exit_and_message(self) -> None:
        status, out, err = run_cli([], b"add a 1 2\nadd a 1 2\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: item 'a' already exists.\n"
        )

    def test_runtime_error_prints_no_partial_output(self) -> None:
        status, out, err = run_cli(
            [], b"add a 1 2\nsize\nadd a 1 2\nsize\n"
        )
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("line 3", err)

    def test_overflow_error(self) -> None:
        status, out, err = run_cli(
            [],
            b"add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n",
        )
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 1: value overflow on item 'b' at capacity 2.\n",
        )

    def test_bom_and_crlf(self) -> None:
        script = b"\xef\xbb\xbfadd a 1 2\r\nadd b 1 3\r\nsolve 1\r\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[b] = 3 (weight=1/1)\n")
        self.assertEqual(err, "")

    def test_bare_cr(self) -> None:
        status, out, err = run_cli([], b"add a 1 2\radd b 1 3\rsolve 1\r")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[b] = 3 (weight=1/1)\n")
        self.assertEqual(err, "")

    def test_invalid_utf8_is_input_error(self) -> None:
        status, out, err = run_cli([], b"add a 1 2\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 10).\n"
        )

    def test_missing_file(self) -> None:
        status, out, err = run_cli(["no-such-file.knap"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("Error: cannot read 'no-such-file.knap': ", err)

    def test_directory_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            status, out, err = run_cli([folder])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("Error: cannot read '", err)

    def test_korean_error_message(self) -> None:
        status, out, err = run_cli([], "add 가 1 2\nremove 가\nremove 가\n".encode("utf-8"))
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 3, column 1: item '가' does not exist.\n"
        )

    def test_blank_and_comment_only_script(self) -> None:
        status, out, err = run_cli([], b"# only a comment\n\n   \n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "")
        self.assertEqual(err, "")

    def test_double_dash_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "--stats")
            with open(path, "wb") as handle:
                handle.write(b"add a 2 5\nsolve 2\n")
            status, out, err = run_cli(["--", path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "[a] = 5 (weight=2/2)\n")
            self.assertEqual(err, "")


if __name__ == "__main__":
    unittest.main()
