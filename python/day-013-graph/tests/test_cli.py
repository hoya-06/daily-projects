"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from graphops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from graphops.errors import UsageError


def run_cli(args, stdin_bytes=b""):
    out = io.StringIO()
    err = io.StringIO()
    status = main(args, stdin=io.BytesIO(stdin_bytes), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class ParseArgsTests(unittest.TestCase):
    def test_defaults(self) -> None:
        options = parse_args([])
        self.assertEqual((options.file, options.variant), ("-", "undirected"))
        self.assertFalse(options.as_json)
        self.assertFalse(options.as_stats)
        self.assertFalse(options.want_help)

    def test_variant_forms(self) -> None:
        self.assertEqual(parse_args(["--variant", "directed"]).variant, "directed")
        self.assertEqual(parse_args(["-v", "directed"]).variant, "directed")
        self.assertEqual(parse_args(["--variant=directed"]).variant, "directed")
        self.assertEqual(parse_args(["file.graph", "-v", "directed"]).file, "file.graph")

    def test_variant_missing_value(self) -> None:
        for flag in ("--variant", "-v"):
            with self.assertRaises(UsageError) as caught:
                parse_args([flag])
            self.assertEqual(str(caught.exception), f"option '{flag}' requires a value.")

    def test_invalid_variant(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--variant", "mixed"])
        self.assertEqual(
            str(caught.exception),
            "invalid variant 'mixed': expected 'undirected' or 'directed'.",
        )

    def test_invalid_variant_allows_help(self) -> None:
        options = parse_args(["--variant", "mixed", "--help"])
        self.assertTrue(options.want_help)

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.graph", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.graph", True))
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
            parse_args(["a.graph", "b.graph", "c.graph"])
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
        self.assertEqual((status, out, err), (EXIT_OK, USAGE, ""))

    def test_short_help(self) -> None:
        status, out, _ = run_cli(["-h"])
        self.assertEqual((status, out), (EXIT_OK, USAGE))

    def test_usage_error_message(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual((status, out), (EXIT_ERROR, ""))
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\nTry 'graphops --help' for more information.\n",
        )

    def test_invalid_variant_usage_error(self) -> None:
        status, _, err = run_cli(["--variant", "mixed"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: invalid variant 'mixed': expected 'undirected' or 'directed'.\n"
            "Try 'graphops --help' for more information.\n",
        )

    def test_stdin_script(self) -> None:
        status, out, err = run_cli([], b"addEdge a b 2\nshortestPath a b\n")
        self.assertEqual((status, out, err), (EXIT_OK, "[a, b] = 2\n", ""))

    def test_dash_reads_stdin(self) -> None:
        status, out, err = run_cli(["-"], b"addEdge a b 1\nvertices\n")
        self.assertEqual((status, out, err), (EXIT_OK, "2\n", ""))

    def test_file_script(self) -> None:
        path = self.write("s.graph", b"addEdge a b 3\nneighbors a\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out, err), (EXIT_OK, "[b(3)]\n", ""))

    def test_directed_variant_flag(self) -> None:
        path = self.write("s.graph", b"addEdge a b 3\nhasEdge b a\n")
        status, out, _ = run_cli(["--variant", "directed", path])
        self.assertEqual((status, out), (EXIT_OK, "false\n"))
        status, out, _ = run_cli([path])
        self.assertEqual((status, out), (EXIT_OK, "true\n"))

    def test_file_with_bom_and_crlf(self) -> None:
        path = self.write("s.graph", b"\xef\xbb\xbfaddEdge a b 1\r\nhasEdge a b\r")
        status, out, _ = run_cli([path])
        self.assertEqual((status, out), (EXIT_OK, "true\n"))

    def test_file_with_bare_cr(self) -> None:
        path = self.write("s.graph", b"addEdge a b 1\raddEdge b c 1\redges\r")
        status, out, _ = run_cli([path])
        self.assertEqual((status, out), (EXIT_OK, "2\n"))

    def test_stats_flag(self) -> None:
        status, out, _ = run_cli(["--stats"], b"addEdge a b 1\n")
        self.assertEqual(status, EXIT_OK)
        self.assertIn("variant               undirected\n", out)
        self.assertIn("vertices              2\n", out)
        self.assertIn("vertexNames           [a, b]\n", out)

    def test_json_flag(self) -> None:
        status, out, _ = run_cli(["--json"], b"addEdge a b 1\n")
        self.assertEqual(status, EXIT_OK)
        self.assertTrue(out.startswith("{\n"))
        self.assertIn('"vertexNames": ["a", "b"]', out)

    def test_script_syntax_error_exit_two(self) -> None:
        status, out, err = run_cli([], b"addEdge a b 1\nbogus x\n")
        self.assertEqual((status, out), (EXIT_ERROR, ""))
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n"
        )

    def test_negative_weight_syntax_error(self) -> None:
        status, out, err = run_cli([], b"addEdge a b -2\n")
        self.assertEqual((status, out), (EXIT_ERROR, ""))
        self.assertEqual(
            err,
            "Error: <stdin>: line 1, column 13: invalid weight '-2': "
            "expected a non-negative integer.\n",
        )

    def test_runtime_error_exit_two_and_no_output(self) -> None:
        status, out, err = run_cli([], b"vertices\nremoveEdge a b\n")
        self.assertEqual((status, out), (EXIT_ERROR, ""))
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: edge 'a' -> 'b' not found.\n"
        )

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        status, _, err = run_cli([], b"neighbors ghost\nwhat\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("line 2, column 1: unknown command 'what'.", err)

    def test_syntax_error_in_named_file(self) -> None:
        path = self.write("bad.graph", b"addEdge a b 1\n  addEdge a b\n")
        status, _, err = run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err, f"Error: {path}: line 2, column 10: addEdge requires 3 arguments.\n"
        )

    def test_missing_file_exit_three(self) -> None:
        missing = os.path.join(self.dir, "nope.graph")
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
        path = self.write("bad.graph", b"addVertex a\xff\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out), (EXIT_INPUT, ""))
        self.assertEqual(
            err, f"Error: '{path}' is not valid UTF-8 (byte offset 11).\n"
        )

    def test_empty_script_succeeds_with_no_output(self) -> None:
        status, out, err = run_cli([], b"")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_comment_only_script_succeeds(self) -> None:
        status, out, err = run_cli([], b"# just a comment\n\n")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))


if __name__ == "__main__":
    unittest.main()
