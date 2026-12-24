"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from trieops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from trieops.errors import UsageError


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

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.trie", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.trie", True))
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

    def test_json_and_stats_flags(self) -> None:
        self.assertTrue(parse_args(["--json"]).as_json)
        self.assertTrue(parse_args(["--stats"]).as_stats)

    def test_unknown_option(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--bogus"])
        self.assertEqual(str(caught.exception), "unknown option '--bogus'.")

    def test_short_unknown_option(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["-x"])
        self.assertEqual(str(caught.exception), "unknown option '-x'.")

    def test_too_many_files(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["a.trie", "b.trie", "c.trie"])
        self.assertEqual(str(caught.exception), "expected at most one input file, got 3.")

    def test_json_and_stats_conflict(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--json", "--stats"])
        self.assertEqual(
            str(caught.exception),
            "options '--json' and '--stats' cannot be used together.",
        )


class CliRunTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.dir = self.temp.name

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write(self, name: str, data: bytes) -> str:
        path = os.path.join(self.dir, name)
        with open(path, "wb") as handle:
            handle.write(data)
        return path

    def test_help_exits_zero(self) -> None:
        status, out, err = run_cli(["--help"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_short_help(self) -> None:
        status, out, _ = run_cli(["-h"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_usage_error_message(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\nTry 'trieops --help' for more information.\n",
        )

    def test_stdin_script(self) -> None:
        status, out, err = run_cli([], b"insert cat\ncontains cat\n")
        self.assertEqual((status, out, err), (EXIT_OK, "true\n", ""))

    def test_dash_reads_stdin(self) -> None:
        status, out, err = run_cli(["-"], b"insert cat\nsize\n")
        self.assertEqual((status, out, err), (EXIT_OK, "1\n", ""))

    def test_file_script(self) -> None:
        path = self.write("s.trie", b"insert a\ninsert ab\nkeys a\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out, err), (EXIT_OK, "[a, ab]\n", ""))

    def test_file_with_bom_and_crlf(self) -> None:
        path = self.write("s.trie", b"\xef\xbb\xbfinsert a\r\ncontains a\r")
        status, out, _ = run_cli([path])
        self.assertEqual((status, out), (EXIT_OK, "true\n"))

    def test_file_with_bare_cr(self) -> None:
        path = self.write("s.trie", b"insert a\rinsert b\rsize\r")
        status, out, _ = run_cli([path])
        self.assertEqual((status, out), (EXIT_OK, "2\n"))

    def test_stats_flag(self) -> None:
        status, out, _ = run_cli(["--stats"], b"insert a\n")
        self.assertEqual(status, EXIT_OK)
        self.assertIn("size                  1\n", out)
        self.assertIn("words                 [a]\n", out)

    def test_json_flag(self) -> None:
        status, out, _ = run_cli(["--json"], b"insert a\n")
        self.assertEqual(status, EXIT_OK)
        self.assertTrue(out.startswith("{\n"))
        self.assertIn('"words": ["a"]', out)

    def test_script_syntax_error_exit_two(self) -> None:
        status, out, err = run_cli([], b"insert a\nbogus x\n")
        self.assertEqual((status, out), (EXIT_ERROR, ""))
        self.assertEqual(
            err,
            "Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n",
        )

    def test_runtime_error_exit_two_and_no_output(self) -> None:
        status, out, err = run_cli([], b"size\ndelete ghost\n")
        self.assertEqual((status, out), (EXIT_ERROR, ""))
        self.assertEqual(
            err,
            "Error: <stdin>: line 2, column 1: word 'ghost' not found.\n",
        )

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        status, _, err = run_cli([], b"delete ghost\nwhat\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("line 2, column 1: unknown command 'what'.", err)

    def test_syntax_error_in_named_file(self) -> None:
        path = self.write("bad.trie", b"insert a\n  keys\n")
        status, _, err = run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            f"Error: {path}: line 2, column 7: keys requires an argument.\n",
        )

    def test_missing_file_exit_three(self) -> None:
        missing = os.path.join(self.dir, "nope.trie")
        status, out, err = run_cli([missing])
        self.assertEqual((status, out), (EXIT_INPUT, ""))
        self.assertEqual(
            err, f"Error: cannot read '{missing}': No such file or directory\n"
        )

    def test_directory_exit_three(self) -> None:
        status, _, err = run_cli([self.dir])
        self.assertEqual(status, EXIT_INPUT)
        self.assertTrue(err.startswith(f"Error: cannot read '{self.dir}': "))

    def test_invalid_utf8_exit_three(self) -> None:
        path = self.write("bad.trie", b"insert a\xff\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out), (EXIT_INPUT, ""))
        self.assertEqual(
            err, f"Error: '{path}' is not valid UTF-8 (byte offset 8).\n"
        )

    def test_empty_script_succeeds_with_no_output(self) -> None:
        status, out, err = run_cli([], b"")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_comment_only_script_succeeds(self) -> None:
        status, out, err = run_cli([], b"# just a comment\n\n")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))


if __name__ == "__main__":
    unittest.main()
