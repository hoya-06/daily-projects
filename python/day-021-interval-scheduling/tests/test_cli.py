"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from intervalops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from intervalops.errors import UsageError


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

    def test_flags(self) -> None:
        self.assertTrue(parse_args(["--json"]).as_json)
        self.assertTrue(parse_args(["--stats"]).as_stats)

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.iv", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.iv", True))
        options = parse_args(["--", "--stats"])
        self.assertEqual(options.file, "--stats")
        self.assertFalse(options.as_stats)

    def test_dash_means_stdin(self) -> None:
        self.assertEqual(parse_args(["-"]).file, "-")

    def test_help_skips_file_count_validation(self) -> None:
        self.assertTrue(parse_args(["a", "b", "--help"]).want_help)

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
            parse_args(["a.iv", "b.iv"])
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
            "Error: unknown option '--nope'.\nTry 'intervalops --help' for more information.\n",
        )

    def test_json_stats_conflict_exit(self) -> None:
        status, out, err = run_cli(["--json", "--stats"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)

    def test_stdin_script(self) -> None:
        script = b"add a 1 4\nadd b 3 5\nschedule\nweighted\ndump\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(
            out,
            "[a] (count=1)\n"
            "[a] = 1 (count=1)\n"
            "a: [1, 4) w=1\n"
            "b: [3, 5) w=1\n",
        )
        self.assertEqual(err, "")

    def test_stdin_with_dash(self) -> None:
        status, out, err = run_cli(["-"], b"merge\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "")
        self.assertEqual(err, "")

    def test_file_input(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "script.iv")
            with open(path, "wb") as handle:
                handle.write(b"add x 1 3\nschedule\n")
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "[x] (count=1)\n")
            self.assertEqual(err, "")

    def test_stats_mode(self) -> None:
        status, out, err = run_cli(["--stats"], b"add a 1 3\nschedule\n")
        self.assertEqual(status, EXIT_OK)
        self.assertIn("lastScheduleCount     1\n", out)
        self.assertIn("lastWeightedValue     -\n", out)
        self.assertEqual(err, "")

    def test_json_mode(self) -> None:
        status, out, err = run_cli(["--json"], b"add a 1 3 4\nweighted\n")
        self.assertEqual(status, EXIT_OK)
        self.assertIn('"lastWeightedValue": 4', out)
        self.assertEqual(err, "")

    def test_runtime_error_no_partial_stdout(self) -> None:
        status, out, err = run_cli([], b"add a 1 3\nschedule\nadd a 2 4\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 1: interval 'a' already exists.\n",
        )

    def test_syntax_error_position(self) -> None:
        status, out, err = run_cli([], b"add a 1 3\nschedule\nadd a 5 5\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 9: "
            "invalid interval: start 5 must be less than end 5.\n",
        )

    def test_syntax_error_beats_runtime_error(self) -> None:
        status, out, err = run_cli([], b"add a 1 3\nadd a 2 4\nbogus\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 3, column 1: unknown command 'bogus'.\n")

    def test_weight_overflow_exit(self) -> None:
        script = b"add a 0 1 9223372036854775807\nadd b 1 2 1\nweighted\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 1: weight overflow on interval 'b'.\n",
        )

    def test_invalid_utf8_exit(self) -> None:
        status, out, err = run_cli([], b"add a 1 3\n\xff")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 10).\n")

    def test_missing_file(self) -> None:
        status, out, err = run_cli(["/no/such/file.iv"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith("Error: cannot read '/no/such/file.iv': "))

    def test_directory_input(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            status, out, err = run_cli([directory])
            self.assertEqual(status, EXIT_INPUT)
            self.assertEqual(out, "")
            self.assertTrue(err.startswith(f"Error: cannot read '{directory}': "))

    def test_bom_and_crlf_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "script.iv")
            with open(path, "wb") as handle:
                handle.write(b"\xef\xbb\xbfadd a 1 3\r\n\r\nschedule\r")
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "[a] (count=1)\n")
            self.assertEqual(err, "")

    def test_file_error_names_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "bad.iv")
            with open(path, "wb") as handle:
                handle.write(b"nope\n")
            status, _, err = run_cli([path])
            self.assertEqual(status, EXIT_ERROR)
            self.assertEqual(err, f"Error: {path}: line 1, column 1: unknown command 'nope'.\n")

    def test_unicode_in_error_message(self) -> None:
        status, _, err = run_cli([], "add 한글이름 1 2\nadd 한글이름 2 3\n".encode("utf-8"))
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: <stdin>: line 2, column 1: interval '한글이름' already exists.\n",
        )


if __name__ == "__main__":
    unittest.main()
