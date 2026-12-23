"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from heapops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from heapops.errors import UsageError


def run_cli(args, stdin_bytes=b""):
    out = io.StringIO()
    err = io.StringIO()
    status = main(args, stdin=io.BytesIO(stdin_bytes), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class ParseArgsTests(unittest.TestCase):
    def test_defaults(self) -> None:
        options = parse_args([])
        self.assertEqual(options.file, "-")
        self.assertEqual(options.variant, "min")
        self.assertFalse(options.as_json)
        self.assertFalse(options.as_stats)
        self.assertFalse(options.want_help)

    def test_variant_long_and_equals(self) -> None:
        self.assertEqual(parse_args(["--variant", "max"]).variant, "max")
        self.assertEqual(parse_args(["--variant=max"]).variant, "max")
        self.assertEqual(parse_args(["-v", "max"]).variant, "max")

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.heap", "--stats", "--variant=max"])
        self.assertEqual((options.file, options.variant, options.as_stats), ("script.heap", "max", True))
        options = parse_args(["--", "--stats"])
        self.assertEqual(options.file, "--stats")
        self.assertFalse(options.as_stats)

    def test_dash_means_stdin(self) -> None:
        self.assertEqual(parse_args(["-"]).file, "-")

    def test_help_returns_before_validation(self) -> None:
        options = parse_args(["--variant", "nope", "--help", "a", "b"])
        self.assertTrue(options.want_help)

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

    def test_variant_missing_value(self) -> None:
        for flag in ("-v", "--variant"):
            with self.assertRaises(UsageError) as caught:
                parse_args([flag])
            self.assertEqual(str(caught.exception), f"option '{flag}' requires a value.")

    def test_invalid_variant(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--variant", "median"])
        self.assertEqual(
            str(caught.exception), "invalid variant 'median': expected 'min' or 'max'."
        )

    def test_invalid_variant_case_sensitive(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--variant", "MIN"])
        self.assertEqual(
            str(caught.exception), "invalid variant 'MIN': expected 'min' or 'max'."
        )

    def test_variant_empty_equals(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--variant="])
        self.assertEqual(
            str(caught.exception), "invalid variant '': expected 'min' or 'max'."
        )

    def test_too_many_files(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["a.heap", "b.heap", "c.heap"])
        self.assertEqual(str(caught.exception), "expected at most one input file, got 3.")

    def test_json_and_stats_conflict(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--json", "--stats"])
        self.assertEqual(
            str(caught.exception),
            "options '--json' and '--stats' cannot be used together.",
        )

    def test_last_variant_wins(self) -> None:
        self.assertEqual(parse_args(["-v", "max", "-v", "min"]).variant, "min")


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

    def test_help_text_and_status(self) -> None:
        for flag in ("-h", "--help"):
            status, out, err = run_cli([flag])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, USAGE)
            self.assertEqual(err, "")
        self.assertTrue(USAGE.startswith("Usage: heapops [options] [FILE]\n"))
        self.assertIn("  -v, --variant NAME  heap variant: min (default) or max\n", USAGE)

    def test_basic_file_run(self) -> None:
        path = self.write("basic.heap", b"push b 2\npush a 1\npeek\nsize\npop\npop\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out, err), (EXIT_OK, "a=1\n2\na=1\nb=2\n", ""))

    def test_max_variant_file_run(self) -> None:
        path = self.write(
            "max.heap", b"push b 2\npush a 1\npush c 3\npeek\nsort\n"
        )
        status, out, _ = run_cli(["--variant", "max", path])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "c=3\nc=3\nb=2\na=1\n")
        status, out, _ = run_cli(["--variant=min", path])
        self.assertEqual(out, "a=1\na=1\nb=2\nc=3\n")

    def test_stdin_default_and_dash(self) -> None:
        data = b"push x 9\npop\n"
        for args in ([], ["-"]):
            status, out, err = run_cli(args, data)
            self.assertEqual((status, out, err), (EXIT_OK, "x=9\n", ""))

    def test_options_after_file(self) -> None:
        path = self.write("opts.heap", b"push a 1\n")
        status, out, _ = run_cli([path, "--stats"])
        self.assertEqual(status, EXIT_OK)
        self.assertIn("variant               min\n", out)

    def test_crlf_cr_bom_input(self) -> None:
        path = self.write("eol.heap", b"\xef\xbb\xbfpush b 2\r\npush a 1\rsize\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out, err), (EXIT_OK, "2\n", ""))

    def test_script_error_message_format(self) -> None:
        path = self.write("err.heap", b"push a 1\n  delete nope\n")
        status, out, err = run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, f"Error: {path}: line 2, column 3: key 'nope' not found.\n")

    def test_script_error_names_stdin(self) -> None:
        status, out, err = run_cli([], b"pop\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 1, column 1: heap is empty.\n")

    def test_syntax_error_beats_earlier_runtime_error(self) -> None:
        status, out, err = run_cli([], b"pop\nbogus\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n")

    def test_failed_run_prints_nothing_on_stdout(self) -> None:
        status, out, err = run_cli([], b"push a 1\npop\npop\nsize\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith("Error: <stdin>: line 3, column 1:"))

    def test_runtime_error_position_after_korean(self) -> None:
        data = "push 안녕 세상\n\t delete 없는키\n".encode("utf-8")
        status, out, err = run_cli([], data)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 2, column 3: key '없는키' not found.\n")

    def test_build_syntax_error_column(self) -> None:
        status, out, err = run_cli([], "build a=1 bad\n".encode("utf-8"))
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 1, column 11: invalid build entry 'bad': expected KEY=VALUE.\n",
        )

    def test_usage_error_format(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\nTry 'heapops --help' for more information.\n",
        )

    def test_invalid_variant_usage_error(self) -> None:
        status, _, err = run_cli(["--variant", "tree"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: invalid variant 'tree': expected 'min' or 'max'.\n"
            "Try 'heapops --help' for more information.\n",
        )

    def test_missing_file(self) -> None:
        missing = os.path.join(self.dir, "missing.heap")
        status, out, err = run_cli([missing])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, f"Error: cannot read '{missing}': No such file or directory\n")

    def test_directory_as_file(self) -> None:
        status, out, err = run_cli([self.dir])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, f"Error: cannot read '{self.dir}': Is a directory\n")

    def test_invalid_utf8_file(self) -> None:
        path = self.write("bad.heap", b"push a 1\n\xff\n")
        status, out, err = run_cli([path])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, f"Error: '{path}' is not valid UTF-8 (byte offset 9).\n")

    def test_invalid_utf8_stdin(self) -> None:
        status, out, err = run_cli([], b"size\n\x80")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 5).\n")

    def test_invalid_utf8_offset_after_korean(self) -> None:
        data = "push 안녕 세상\n".encode("utf-8") + b"\xea\xb0"
        offset = len("push 안녕 세상\n".encode("utf-8"))
        status, _, err = run_cli([], data)
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(err, f"Error: '<stdin>' is not valid UTF-8 (byte offset {offset}).\n")

    def test_stats_mode(self) -> None:
        status, out, err = run_cli(["--stats", "--variant", "max"], b"push b 2\npush a 1\n")
        self.assertEqual((status, err), (EXIT_OK, ""))
        self.assertIn("variant               max\n", out)
        self.assertIn("size                  2\n", out)
        self.assertIn("entries               [b=2, a=1]\n", out)

    def test_json_mode(self) -> None:
        status, out, err = run_cli(["--json"], b"push b 2\npush a 1\n")
        self.assertEqual((status, err), (EXIT_OK, ""))
        self.assertTrue(out.startswith("{\n"))
        self.assertIn('  "variant": "min",\n', out)
        self.assertTrue(out.endswith("}\n"))

    def test_missing_file_with_stats_still_input_error(self) -> None:
        status, _, err = run_cli(["--stats", os.path.join(self.dir, "none.heap")])
        self.assertEqual(status, EXIT_INPUT)
        self.assertIn("cannot read", err)

    def test_build_missing_argument_error(self) -> None:
        status, out, err = run_cli([], b"build\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 1, column 6: build requires at least one argument.\n")

    def test_empty_stdin_is_success(self) -> None:
        status, out, err = run_cli([])
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_json_stats_conflict_has_no_side_effects(self) -> None:
        status, out, err = run_cli(["--json", "--stats"], b"push a 1\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)


if __name__ == "__main__":
    unittest.main()
