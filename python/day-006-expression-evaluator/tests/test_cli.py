"""Tests for the command line, input reading and exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from exprcalc.cli import EXIT_INPUT, EXIT_OK, EXIT_USAGE, USAGE, main, parse_args
from exprcalc.errors import UsageError
from exprcalc.reader import EVAL_NAME, STDIN_NAME, decode_utf8


def run(argv, stdin_bytes: bytes = b""):
    out = io.StringIO()
    err = io.StringIO()
    status = main(argv=argv, stdin=io.BytesIO(stdin_bytes), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class ParseArgsTests(unittest.TestCase):
    def test_defaults(self) -> None:
        options = parse_args([])
        self.assertEqual(options.source, "-")
        self.assertEqual(options.evals, [])
        self.assertFalse(options.as_json)
        self.assertFalse(options.want_help)

    def test_eval_forms(self) -> None:
        self.assertEqual(parse_args(["-e", "1+2"]).evals, ["1+2"])
        self.assertEqual(parse_args(["--eval", "1+2"]).evals, ["1+2"])
        self.assertEqual(parse_args(["--eval=1+2"]).evals, ["1+2"])

    def test_repeated_eval(self) -> None:
        self.assertEqual(parse_args(["-e", "x=1", "-e", "x"]).evals, ["x=1", "x"])

    def test_file_and_dash(self) -> None:
        self.assertEqual(parse_args(["a.expr"]).source, "a.expr")
        self.assertEqual(parse_args(["-"]).source, "-")
        self.assertEqual(parse_args(["--", "-e"]).source, "-e")

    def test_option_after_file(self) -> None:
        options = parse_args(["a.expr", "--json"])
        self.assertEqual(options.source, "a.expr")
        self.assertTrue(options.as_json)

    def test_usage_errors(self) -> None:
        for argv in (
            ["--bogus"],
            ["-e"],
            ["--eval"],
            ["a", "b"],
            ["a", "-e", "1"],
            ["-e", "1", "-"],
        ):
            with self.subTest(argv=argv):
                with self.assertRaises(UsageError):
                    parse_args(argv)

    def test_help_flags(self) -> None:
        self.assertTrue(parse_args(["--help"]).want_help)
        self.assertTrue(parse_args(["-h"]).want_help)


class DecodeTests(unittest.TestCase):
    def test_plain(self) -> None:
        self.assertEqual(decode_utf8("1 + 2".encode("utf-8"), "<x>"), "1 + 2")

    def test_bom_removed_once(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf1", "<x>"), "1")
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbf1", "<x>"), "\ufeff1")

    def test_invalid_utf8_names_offset(self) -> None:
        with self.assertRaises(Exception) as caught:
            decode_utf8(b"1 + \xff", "<x>")
        self.assertEqual(str(caught.exception), "'<x>' is not valid UTF-8 (byte offset 4).")


class CliTests(unittest.TestCase):
    def test_eval_prints_result(self) -> None:
        status, out, err = run(["-e", "1 + 2 * 3"])
        self.assertEqual((status, out, err), (EXIT_OK, "7\n", ""))

    def test_eval_decimal(self) -> None:
        status, out, err = run(["--eval", "0.1 + 0.2"])
        self.assertEqual((status, out, err), (EXIT_OK, "0.3\n", ""))

    def test_repeated_eval_runs_in_order(self) -> None:
        status, out, err = run(["-e", "x = 2", "-e", "x * 3"])
        self.assertEqual((status, out, err), (EXIT_OK, "6\n", ""))

    def test_json_output(self) -> None:
        status, out, err = run(["--json", "-e", "x = 1.5; x * 2"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(
            out,
            "{\n"
            '  "results": [\n'
            '    "3"\n'
            "  ],\n"
            '  "variables": {\n'
            '    "x": "1.5"\n'
            "  }\n"
            "}\n",
        )
        self.assertEqual(err, "")

    def test_json_with_no_results(self) -> None:
        status, out, err = run(["--json", "-e", "x = 2"])
        self.assertEqual(
            (status, out, err),
            (EXIT_OK, '{\n  "results": [],\n  "variables": {\n    "x": "2"\n  }\n}\n', ""),
        )

    def test_stdin(self) -> None:
        status, out, err = run([], stdin_bytes=b"2 + 3\n4 + 5\n")
        self.assertEqual((status, out, err), (EXIT_OK, "5\n9\n", ""))

    def test_stdin_dash(self) -> None:
        status, out, err = run(["-"], stdin_bytes=b"10 / 4")
        self.assertEqual((status, out, err), (EXIT_OK, "2.5\n", ""))

    def test_empty_input(self) -> None:
        status, out, err = run([], stdin_bytes=b"  \n")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_multiline_with_crlf_and_bare_cr(self) -> None:
        status, out, err = run([], stdin_bytes=b"1\r\n2\r3")
        self.assertEqual((status, out, err), (EXIT_OK, "1\n2\n3\n", ""))

    def test_bom_is_ignored(self) -> None:
        status, out, err = run([], stdin_bytes=b"\xef\xbb\xbf1 + 1")
        self.assertEqual((status, out, err), (EXIT_OK, "2\n", ""))

    def test_file_input(self) -> None:
        with tempfile.NamedTemporaryFile("wb", suffix=".expr", delete=False) as handle:
            handle.write("x = 10; x / 4\n".encode("utf-8"))
            path = handle.name
        try:
            status, out, err = run([path])
            self.assertEqual((status, out, err), (EXIT_OK, "2.5\n", ""))
        finally:
            os.unlink(path)

    def test_missing_file(self) -> None:
        status, out, err = run(["definitely-not-here.expr"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("cannot read 'definitely-not-here.expr'", err)
        self.assertIn("Error: ", err)

    def test_invalid_utf8_file(self) -> None:
        with tempfile.NamedTemporaryFile("wb", suffix=".expr", delete=False) as handle:
            handle.write(b"1 + \x80")
            path = handle.name
        try:
            status, out, err = run([path])
            self.assertEqual(status, EXIT_INPUT)
            self.assertEqual(
                err, f"Error: '{path}' is not valid UTF-8 (byte offset 4).\n"
            )
        finally:
            os.unlink(path)

    def test_syntax_error_message(self) -> None:
        status, out, err = run(["-e", "1 + * 2"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, f"Error: {EVAL_NAME}: line 1, column 5: unexpected '*'.\n")

    def test_error_position_in_multiline_eval(self) -> None:
        status, out, err = run(["-e", "1\n2 / 0"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(err, "Error: <expr>: line 2, column 3: division by zero.\n")

    def test_error_position_from_stdin(self) -> None:
        status, out, err = run([], stdin_bytes=b"1 +\n  @")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(
            err, f"Error: {STDIN_NAME}: line 2, column 3: unexpected character '@'.\n"
        )

    def test_error_position_counts_code_points(self) -> None:
        status, out, err = run(["-e", "1 + ‘2’"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(
            err, "Error: <expr>: line 1, column 5: unexpected character '‘'.\n"
        )

    def test_undefined_variable(self) -> None:
        status, out, err = run(["-e", "total * 2"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(
            err, "Error: <expr>: line 1, column 1: undefined variable 'total'.\n"
        )

    def test_runtime_error_prints_no_partial_output(self) -> None:
        status, out, err = run(["-e", "1 + 1; 1 / 0; 5"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <expr>: line 1, column 10: division by zero.\n")

    def test_overflow_error(self) -> None:
        status, out, err = run(["-e", "1000000000000 * 2"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(
            err, "Error: <expr>: line 1, column 15: arithmetic overflow.\n"
        )

    def test_usage_error(self) -> None:
        status, out, err = run(["--bogus"])
        self.assertEqual(status, EXIT_USAGE)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\n"
            "Try 'exprcalc --help' for more information.\n",
        )

    def test_missing_option_value(self) -> None:
        status, out, err = run(["-e"])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("option '-e' requires a value.", err)

    def test_file_and_eval_conflict(self) -> None:
        status, out, err = run(["a.expr", "-e", "1"])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("an input file and --eval cannot be used together.", err)

    def test_too_many_files(self) -> None:
        status, out, err = run(["a", "b"])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("expected at most one input file, got 2.", err)

    def test_help(self) -> None:
        status, out, err = run(["--help"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_wins_after_valid_options(self) -> None:
        status, out, err = run(["--json", "-h"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)


if __name__ == "__main__":
    unittest.main()
