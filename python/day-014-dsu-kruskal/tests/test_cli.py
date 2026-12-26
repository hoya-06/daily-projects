"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from dsuops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from dsuops.errors import UsageError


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
        options = parse_args(["script.dsu", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.dsu", True))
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
            parse_args(["-v", "directed"])
        self.assertEqual(str(caught.exception), "unknown option '-v'.")

    def test_too_many_files(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["a.dsu", "b.dsu"])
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
            "Error: unknown option '--nope'.\nTry 'dsuops --help' for more information.\n",
        )

    def test_json_stats_conflict_exit(self) -> None:
        status, out, err = run_cli(["--json", "--stats"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)

    def test_stdin_script(self) -> None:
        script = b"add a\nadd b\nunion a b\nsame a b\nfind b\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "true\na\n")
        self.assertEqual(err, "")

    def test_stdin_with_dash(self) -> None:
        status, out, err = run_cli(["-"], b"add a\ncomponents\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[[a]]\n")
        self.assertEqual(err, "")

    def test_file_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "script.dsu")
            with open(path, "wb") as handle:
                handle.write("add a\nadd b\nedge a b 3\nmst\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "[a-b(3)] = 3\n")
            self.assertEqual(err, "")

    def test_stats_and_json_from_stdin(self) -> None:
        script = b"add a\nadd b\nedge a b 3\nmst\n"
        status, stats_out, _ = run_cli(["--stats"], script)
        self.assertEqual(status, EXIT_OK)
        self.assertIn("lastMstWeight         3\n", stats_out)
        status, json_out, _ = run_cli(["--json"], script)
        self.assertEqual(status, EXIT_OK)
        self.assertIn('"lastMstWeight": 3\n', json_out)

    def test_missing_file_is_input_error(self) -> None:
        status, out, err = run_cli(["no-such-file.dsu"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: cannot read 'no-such-file.dsu': No such file or directory\n"
        )

    def test_directory_is_input_error(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            status, out, err = run_cli([folder])
            self.assertEqual(status, EXIT_INPUT)
            self.assertEqual(out, "")
            self.assertTrue(err.startswith(f"Error: cannot read '{folder}': "))
            self.assertTrue(err.endswith("\n"))

    def test_invalid_utf8_is_input_error(self) -> None:
        status, out, err = run_cli([], b"add a\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 6).\n"
        )

    def test_bom_crlf_script(self) -> None:
        script = b"\xef\xbb\xbfadd a\r\nadd b\r\nunion a b\r\ncomponents\r\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[[a, b]]\n")
        self.assertEqual(err, "")

    def test_script_error_names_stdin_and_position(self) -> None:
        status, out, err = run_cli([], b"add a\n  add a\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 3: vertex 'a' already exists.\n"
        )

    def test_script_error_names_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "broken.dsu")
            with open(path, "wb") as handle:
                handle.write(b"add a\nedge a a 1\n")
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_ERROR)
            self.assertEqual(out, "")
            self.assertEqual(
                err,
                f"Error: {path}: line 2, column 1: self-loop on 'a' is not allowed.\n",
            )

    def test_failed_run_prints_no_partial_stdout(self) -> None:
        script = b"add a\nadd b\ncomponents\nfind missing\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("vertex 'missing' does not exist.", err)

    def test_syntax_error_beats_runtime_error(self) -> None:
        script = b"find missing\nadd a b\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("line 2, column 7: unexpected argument 'b'.", err)

    def test_unicode_script(self) -> None:
        script = "add 안녕\nadd 👋\nedge 안녕 👋 5\nmst\n".encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[안녕-👋(5)] = 5\n")
        self.assertEqual(err, "")


if __name__ == "__main__":
    unittest.main()
