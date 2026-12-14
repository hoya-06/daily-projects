"""Tests for the command line: parsing, exit statuses and output selection."""

import io
import os
import tempfile
import unittest

from textstats import cli
from textstats.cli import Options, parse_args
from textstats.errors import UsageError


class ParseArgsTests(unittest.TestCase):
    def test_defaults_read_standard_input(self):
        self.assertEqual(parse_args([]), Options("-", 10, False, False, False))

    def test_file_is_taken_positionally(self):
        self.assertEqual(parse_args(["notes.txt"]).source, "notes.txt")

    def test_dash_means_standard_input(self):
        self.assertEqual(parse_args(["-"]).source, "-")

    def test_top_short_and_long(self):
        self.assertEqual(parse_args(["-n", "3"]).top, 3)
        self.assertEqual(parse_args(["--top", "4"]).top, 4)

    def test_top_with_equals_sign(self):
        self.assertEqual(parse_args(["--top=7"]).top, 7)

    def test_ignore_case_flags(self):
        self.assertTrue(parse_args(["-i"]).ignore_case)
        self.assertTrue(parse_args(["--ignore-case"]).ignore_case)

    def test_json_flag(self):
        self.assertTrue(parse_args(["--json"]).as_json)

    def test_help_flags(self):
        self.assertTrue(parse_args(["-h"]).want_help)
        self.assertTrue(parse_args(["--help"]).want_help)

    def test_options_after_the_file(self):
        options = parse_args(["notes.txt", "--top", "2", "-i"])
        self.assertEqual((options.source, options.top, options.ignore_case), ("notes.txt", 2, True))

    def test_double_dash_stops_option_parsisng(self):
        self.assertEqual(parse_args(["--", "--weird-name.txt"]).source, "--weird-name.txt")

    def test_unknown_option_is_rejected(self):
        with self.assertRaises(UsageError) as ctx:
            parse_args(["--nope"])
        self.assertIn("unknown option", str(ctx.exception))

    def test_top_needs_a_value(self):
        with self.assertRaises(UsageError) as ctx:
            parse_args(["--top"])
        self.assertIn("requires a value", str(ctx.exception))

    def test_top_must_be_a_number(self):
        with self.assertRaises(UsageError) as ctx:
            parse_args(["--top", "many"])
        self.assertIn("not a positive whole number", str(ctx.exception))

    def test_top_must_be_positive(self):
        with self.assertRaises(UsageError) as ctx:
            parse_args(["--top", "0"])
        self.assertIn("at least 1", str(ctx.exception))

    def test_top_rejects_fraction(self):
        with self.assertRaises(UsageError):
            parse_args(["--top", "2.5"])

    def test_only_one_file(self):
        with self.assertRaises(UsageError) as ctx:
            parse_args(["a.txt", "b.txt"])
        self.assertIn("at most one input file", str(ctx.exception))


class MainTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)

    def write(self, name, data):
        path = os.path.join(self.directory.name, name)
        mode = "wb" if isinstance(data, bytes) else "w"
        with open(path, mode, **({} if mode == "wb" else {"encoding": "utf-8"})) as handle:
            handle.write(data)
        return path

    def run_cli(self, *argv, stdin=b""):
        out, err = io.StringIO(), io.StringIO()
        code = cli.main(list(argv), stdin=io.BytesIO(stdin), stdout=out, stderr=err)
        return code, out.getvalue(), err.getvalue()

    def test_reports_a_file(self):
        path = self.write("note.txt", "One two two.\nThree three three.\n")
        code, out, err = self.run_cli("--top", "2", path)
        self.assertEqual(code, 0)
        self.assertEqual(err, "")
        self.assertIn("lines       2", out)
        self.assertIn("words       6", out)
        self.assertIn("sentences   2", out)
        self.assertIn("top 2 words of 4 distinct (case-sensitive):", out)

    def test_reads_standard_input(self):
        code, out, _ = self.run_cli(stdin="Hello hello.\n".encode("utf-8"))
        self.assertEqual(code, 0)
        self.assertIn("words       2", out)

    def test_dash_reads_standard_input(self):
        code, out, _ = self.run_cli("-", stdin=b"a b c")
        self.assertEqual(code, 0)
        self.assertIn("words       3", out)

    def test_json_output(self):
        path = self.write("note.txt", "a a b")
        code, out, _ = self.run_cli("--json", path)
        self.assertEqual(code, 0)
        self.assertTrue(out.startswith("{\n"))
        self.assertIn(f'"input": "{path}"', out)

    def test_utf8_input_counts_characters_and_bytes(self):
        path = self.write("korean.txt", "안녕하세요\n")
        code, out, _ = self.run_cli(path)
        self.assertEqual(code, 0)
        self.assertIn("characters  6", out)
        self.assertIn("bytes       16", out)

    def test_missing_file_is_an_input_error(self):
        code, out, err = self.run_cli(os.path.join(self.directory.name, "absent.txt"))
        self.assertEqual(code, cli.EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertIn("cannot read", err)
        self.assertIn("No such file or directory", err)

    def test_invalid_utf8_is_reported_with_an_offset(self):
        path = self.write("bad.txt", b"ok \xff\n")
        code, _, err = self.run_cli(path)
        self.assertEqual(code, cli.EXIT_INPUT)
        self.assertIn("is not valid UTF-8 (byte offset 3)", err)

    def test_usage_error_exit_status(self):
        code, out, err = self.run_cli("--top", "zero")
        self.assertEqual(code, cli.EXIT_USAGE)
        self.assertEqual(out, "")
        self.assertIn("Error:", err)
        self.assertIn("Try 'textstats --help' for more information.", err)

    def test_help_prints_usage_and_succeeds(self):
        code, out, err = self.run_cli("--help")
        self.assertEqual(code, 0)
        self.assertEqual(err, "")
        self.assertTrue(out.startswith("Usage: textstats"))
        self.assertIn("--ignore-case", out)

    def test_help_wins_over_a_bad_file(self):
        code, out, _ = self.run_cli("--help", "missing.txt")
        self.assertEqual(code, 0)
        self.assertIn("Usage: textstats", out)

    def test_empty_file(self):
        path = self.write("empty.txt", "")
        code, out, _ = self.run_cli(path)
        self.assertEqual(code, 0)
        self.assertIn("top 0 words of 0 distinct", out)


if __name__ == "__main__":
    unittest.main()
