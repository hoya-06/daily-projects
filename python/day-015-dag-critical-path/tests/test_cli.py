"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from dagops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from dagops.errors import UsageError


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
        options = parse_args(["script.dag", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.dag", True))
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
            parse_args(["a.dag", "b.dag"])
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
            "Error: unknown option '--nope'.\nTry 'dagops --help' for more information.\n",
        )

    def test_json_stats_conflict_exit(self) -> None:
        status, out, err = run_cli(["--json", "--stats"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)

    def test_stdin_script(self) -> None:
        script = b"addVertex a\naddVertex b\naddEdge a b 3\ntoposort\ncriticalPath\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[a, b]\n[a, b] = 3\n")
        self.assertEqual(err, "")

    def test_stdin_with_dash(self) -> None:
        status, out, err = run_cli(["-"], b"addVertex a\nempty\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "false\n")
        self.assertEqual(err, "")

    def test_file_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "script.dag")
            with open(path, "wb") as handle:
                handle.write("addVertex a\naddVertex b\naddEdge a b 2\nschedule\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(
                out,
                "a: earliest=0, latest=0, slack=0\n"
                "b: earliest=2, latest=2, slack=0\n",
            )
            self.assertEqual(err, "")

    def test_stats_and_json_from_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "s.dag")
            with open(path, "wb") as handle:
                handle.write(b"addVertex a\ntoposort\n")
            status, out, err = run_cli(["--stats", path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(err, "")
            self.assertIn("lastOrder             [a]\n", out)
            self.assertIn("lastDuration          -\n", out)
            status, out, err = run_cli([path, "--json"])
            self.assertEqual(status, EXIT_OK)
            self.assertIn('"lastOrder": ["a"]', out)
            self.assertIn('"lastDuration": null', out)

    def test_script_error_exit_and_message(self) -> None:
        status, out, err = run_cli([], b"addVertex a\naddVertex a\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: vertex 'a' already exists.\n"
        )

    def test_runtime_error_prints_no_partial_output(self) -> None:
        status, out, err = run_cli(
            [], b"addVertex a\nvertices\naddVertex a\nvertices\n"
        )
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("line 3", err)

    def test_cycle_error(self) -> None:
        status, out, err = run_cli(
            [], b"addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ntoposort\n"
        )
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 5, column 1: cycle detected: [a, b].\n"
        )

    def test_bom_and_crlf(self) -> None:
        script = b"\xef\xbb\xbfaddVertex a\r\naddVertex b\r\naddEdge a b 1\r\ntoposort\r\n"
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[a, b]\n")
        self.assertEqual(err, "")

    def test_bare_cr(self) -> None:
        status, out, err = run_cli([], b"addVertex a\raddVertex b\rtoposort\r")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[a, b]\n")
        self.assertEqual(err, "")

    def test_invalid_utf8_is_input_error(self) -> None:
        status, out, err = run_cli([], b"addVertex a\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 12).\n"
        )

    def test_missing_file(self) -> None:
        status, out, err = run_cli(["no-such-file.dag"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("Error: cannot read 'no-such-file.dag': ", err)

    def test_directory_input(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            status, out, err = run_cli([folder])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("Error: cannot read '", err)

    def test_korean_error_message(self) -> None:
        status, out, err = run_cli([], "addVertex 가\naddVertex 가\n".encode("utf-8"))
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: vertex '가' already exists.\n"
        )

    def test_blank_and_comment_only_script(self) -> None:
        status, out, err = run_cli([], b"# only a comment\n\n   \n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "")
        self.assertEqual(err, "")
