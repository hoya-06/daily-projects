"""The command line: options, streams, exit statuses and messages."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from csvagg.cli import main

SAMPLE = "id,name,score\n1,Alice,82.5\n2,Bob,91\n3,Carol,\n"


def run(argv, data: bytes = b"") -> tuple:
    """Runs the CLI with captured streams and returns (status, out, err)."""
    out, err = io.StringIO(), io.StringIO()
    status = main(argv, stdin=io.BytesIO(data), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class TemporaryFiles:
    """Writes a file for one test and removes it afterwards."""

    def write_file(self, contents: bytes, name: str = "data.csv") -> str:
        handle, path = tempfile.mkstemp(suffix="-" + name)
        with os.fdopen(handle, "wb") as stream:
            stream.write(contents)
        self.addCleanup(os.remove, path)
        return path


class StdinTests(unittest.TestCase):
    def test_stdin_is_the_default_source(self):
        status, out, _ = run([], SAMPLE.encode("utf-8"))
        self.assertEqual(status, 0)
        self.assertIn("input      <stdin>", out)

    def test_dash_means_stdin(self):
        status, out, _ = run(["-"], SAMPLE.encode("utf-8"))
        self.assertEqual(status, 0)
        self.assertIn("rows       3", out)

    def test_empty_stdin(self):
        status, _, err = run([], b"")
        self.assertEqual(status, 3)
        self.assertEqual(err, "Error: input is empty: no header row.\n")

    def test_invalid_utf8_from_stdin_names_the_offset(self):
        status, _, err = run([], b"a\n\xff\n")
        self.assertEqual(status, 3)
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 2).\n"
        )


class FileTests(TemporaryFiles, unittest.TestCase):
    def test_file_is_read(self):
        path = self.write_file(SAMPLE.encode("utf-8"))
        status, out, _ = run([path])
        self.assertEqual(status, 0)
        self.assertIn(f"input      {path}", out)
        self.assertIn("rows       3", out)

    def test_missing_file(self):
        status, _, err = run(["does-not-exist.csv"])
        self.assertEqual(status, 3)
        self.assertIn("Error: cannot read 'does-not-exist.csv':", err)

    def test_directory(self):
        status, _, err = run([tempfile.gettempdir()])
        self.assertEqual(status, 3)
        self.assertIn("Error: cannot read", err)

    def test_invalid_utf8_in_a_file(self):
        path = self.write_file(b"a,b\n\xc3\x28,2\n")
        status, _, err = run([path])
        self.assertEqual(status, 3)
        self.assertEqual(
            err, f"Error: '{path}' is not valid UTF-8 (byte offset 4).\n"
        )

    def test_malformed_csv_reports_line_and_column(self):
        path = self.write_file(b"a,b\n1,x\"y\n")
        status, _, err = run([path])
        self.assertEqual(status, 3)
        self.assertEqual(
            err, "Error: line 2, column 4: quote in unquoted field.\n"
        )


class OptionTests(unittest.TestCase):
    def test_help_goes_to_stdout_and_succeeds(self):
        status, out, err = run(["--help"])
        self.assertEqual(status, 0)
        self.assertEqual(err, "")
        self.assertTrue(out.startswith("Usage: csvagg"))

    def test_short_help(self):
        status, out, _ = run(["-h"])
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("Usage: csvagg"))

    def test_stats_adds_aggregates(self):
        status, out, _ = run(["--stats"], SAMPLE.encode("utf-8"))
        self.assertEqual(status, 0)
        self.assertIn("mean", out)
        self.assertIn("173.5", out)

    def test_short_stats(self):
        _, out, _ = run(["-s"], SAMPLE.encode("utf-8"))
        self.assertIn(" mean", out)

    def test_json(self):
        status, out, _ = run(["--json"], SAMPLE.encode("utf-8"))
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("{\n"))
        self.assertTrue(out.endswith("}\n"))

    def test_json_with_stats(self):
        _, out, _ = run(["--json", "--stats"], SAMPLE.encode("utf-8"))
        self.assertIn('"stats": true', out)
        self.assertIn('"mean": 86.75', out)

    def test_semicolon_delimiter(self):
        status, out, _ = run(["-d", ";", "--stats"], b"a;b\n1;2\n")
        self.assertEqual(status, 0)
        self.assertIn("delimiter  ;", out)
        self.assertIn("columns    2", out)

    def test_delimiter_with_equals_sign(self):
        _, out, _ = run(["--delimiter=;"], b"a;b\n1;2\n")
        self.assertIn("delimiter  ;", out)

    def test_delimiter_named_tab(self):
        _, out, _ = run(["-d", "tab"], b"a\tb\n1\t2\n")
        self.assertIn("delimiter  \\t", out)

    def test_delimiter_named_pipe(self):
        _, out, _ = run(["--delimiter", "pipe"], b"a|b\n1|2\n")
        self.assertIn("delimiter  |", out)

    def test_delimiter_named_semicolon(self):
        _, out, _ = run(["-d", "semicolon"], b"a;b\n1;2\n")
        self.assertIn("delimiter  ;", out)

    def test_delimiter_named_comma(self):
        _, out, _ = run(["-d", "comma"], b"a,b\n1,2\n")
        self.assertIn("delimiter  ,", out)

    def test_delimiter_case_is_ignored(self):
        _, out, _ = run(["-d", "TAB"], b"a\tb\n1\t2\n")
        self.assertIn("delimiter  \\t", out)

    def test_double_dash_ends_options(self):
        status, out, _ = run(["--", "samples/sample.csv"])
        self.assertEqual(status, 0)
        self.assertIn("input      samples/sample.csv", out)

    def test_options_may_follow_the_file(self):
        status, out, _ = run(["samples/sample.csv", "--stats"])
        self.assertEqual(status, 0)
        self.assertIn(" mean", out)


class UsageErrorTests(unittest.TestCase):
    def assertUsageError(self, argv, message):
        status, out, err = run(argv)
        self.assertEqual(status, 2)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            f"Error: {message}\nTry 'csvagg --help' for more information.\n",
        )

    def test_unknown_option(self):
        self.assertUsageError(["--nope"], "unknown option '--nope'.")

    def test_missing_delimiter_value(self):
        self.assertUsageError(["-d"], "option '-d' requires a value.")

    def test_delimiter_too_long(self):
        self.assertUsageError(
            ["--delimiter", "ab"], "delimiter must be exactly one character, got 'ab'."
        )

    def test_delimiter_empty(self):
        self.assertUsageError(
            ["--delimiter", ""], "delimiter must be exactly one character, got ''."
        )

    def test_delimiter_not_printable(self):
        self.assertUsageError(
            ["--delimiter", "\x01"], "delimiter must be a printable ASCII character."
        )

    def test_delimiter_non_ascii(self):
        self.assertUsageError(
            ["--delimiter", "\u00b7"], "delimiter must be a printable ASCII character."
        )

    def test_delimiter_quote(self):
        self.assertUsageError(
            ["--delimiter", '"'], "the delimiter cannot be a double quote."
        )

    def test_two_files(self):
        self.assertUsageError(
            ["a.csv", "b.csv"], "expected at most one input file, got 2."
        )

    def test_usage_error_wins_over_input(self):
        status, _, _ = run(["--nope", "missing.csv"])
        self.assertEqual(status, 2)


class EndToEndTests(unittest.TestCase):
    def test_sample_report(self):
        status, out, _ = run(["samples/sample.csv", "--stats"])
        self.assertEqual(status, 0)
        self.assertEqual(
            out,
            "input      samples/sample.csv\n"
            "delimiter  ,\n"
            "rows       8\n"
            "columns    5\n"
            "\n"
            "column  type     count  empty  distinct  min  max     sum   mean\n"
            "id      integer      8      0         8    1    8      36   4.50\n"
            "name    text         8      0         8    -    -       -      -\n"
            "score   decimal      7      1         7   67   95  576.75  82.39\n"
            "city    text         7      1         3    -    -       -      -\n"
            "note    text         3      5         3    -    -       -      -\n",
        )

    def test_quoted_content_reaches_the_report(self):
        status, out, _ = run(["--json"], 'a\n"x,y"\n'.encode("utf-8"))
        self.assertEqual(status, 0)
        self.assertIn('"rows": 1', out)


if __name__ == "__main__":
    unittest.main()
