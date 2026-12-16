"""The command line: options, streams, exit statuses and messages."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from jsonread.cli import main

SAMPLE = b'{"user": {"name": "\\uc548\\uc131\\ud638"}, "items": [1, 2.5], "ok": true}'


def run(argv, data: bytes = b""):
    out, err = io.StringIO(), io.StringIO()
    status = main(argv, stdin=io.BytesIO(data), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class TemporaryFiles:
    def write_file(self, contents: bytes, name: str = "data.json") -> str:
        handle, path = tempfile.mkstemp(suffix="-" + name)
        with os.fdopen(handle, "wb") as stream:
            stream.write(contents)
        self.addCleanup(os.remove, path)
        return path


class StdinTests(unittest.TestCase):
    def test_stdin_is_the_default_source(self):
        status, out, _ = run([], SAMPLE)
        self.assertEqual(status, 0)
        self.assertIn("input         <stdin>\n", out)

    def test_dash_means_stdin(self):
        status, out, _ = run(["-"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertIn("root          object\n", out)

    def test_empty_stdin_is_a_json_error(self):
        status, _, err = run([], b"")
        self.assertEqual(status, 3)
        self.assertEqual(
            err,
            "Error: line 1, column 1: unexpected end of input where a value was expected.\n",
        )

    def test_invalid_utf8_from_stdin_names_the_offset(self):
        status, _, err = run([], b'["\xff"]')
        self.assertEqual(status, 3)
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 2).\n")

    def test_bom_from_stdin_is_accepted(self):
        status, out, _ = run([], b"\xef\xbb\xbf[1]")
        self.assertEqual(status, 0)
        self.assertIn("root          array\n", out)


class FileTests(TemporaryFiles, unittest.TestCase):
    def test_file_is_read(self):
        path = self.write_file(SAMPLE)
        status, out, _ = run([path])
        self.assertEqual(status, 0)
        self.assertIn(f"input         {path}\n", out)

    def test_summary_json(self):
        path = self.write_file(SAMPLE)
        status, out, _ = run(["--json", path])
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("{\n"))
        self.assertTrue(out.endswith("}\n"))
        self.assertIn('"root": "object"', out)

    def test_missing_file(self):
        status, _, err = run(["does-not-exist.json"])
        self.assertEqual(status, 3)
        self.assertTrue(err.startswith("Error: cannot read 'does-not-exist.json':"))

    def test_directory(self):
        status, _, err = run([tempfile.gettempdir()])
        self.assertEqual(status, 3)
        self.assertTrue(err.startswith("Error: cannot read"))

    def test_invalid_utf8_in_a_file(self):
        path = self.write_file(b'["\xc3\x28"]')
        status, _, err = run([path])
        self.assertEqual(status, 3)
        self.assertEqual(err, f"Error: '{path}' is not valid UTF-8 (byte offset 2).\n")

    def test_bom_in_a_file(self):
        path = self.write_file(b'\xef\xbb\xbf{"a": 1}')
        status, out, _ = run([path])
        self.assertEqual(status, 0)
        self.assertIn("  object      1\n", out)

    def test_malformed_json_reports_line_and_column(self):
        path = self.write_file(b'{\n  "a": [1, 2,]\n}')
        status, _, err = run([path])
        self.assertEqual(status, 3)
        self.assertEqual(
            err,
            "Error: line 2, column 14: trailing comma in an array is not allowed.\n",
        )

    def test_file_after_double_dash(self):
        path = self.write_file(b"[]")
        status, out, _ = run(["--", path])
        self.assertEqual(status, 0)
        self.assertIn(f"input         {path}\n", out)


class OptionTests(unittest.TestCase):
    def test_help_goes_to_stdout_and_succeeds(self):
        status, out, err = run(["--help"])
        self.assertEqual(status, 0)
        self.assertEqual(err, "")
        self.assertTrue(out.startswith("Usage: jsonread"))

    def test_short_help(self):
        status, out, _ = run(["-h"])
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("Usage: jsonread"))

    def test_help_does_not_read_input(self):
        status, out, _ = run(["--help", "does-not-exist.json"])
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("Usage: jsonread"))

    def test_path_prints_a_string(self):
        status, out, _ = run(["--path", "user.name"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "안성호\n")

    def test_short_path(self):
        status, out, _ = run(["-p", "items[1]"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "2.5\n")

    def test_path_with_equals_sign(self):
        status, out, _ = run(["--path=ok"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "true\n")

    def test_path_prints_a_container_as_compact_json(self):
        status, out, _ = run(["--path", "user"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, '{"name":"안성호"}\n')

    def test_path_with_json_quotes_a_string(self):
        status, out, _ = run(["--path", "user.name", "--json"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, '"안성호"\n')

    def test_path_with_json_on_a_container(self):
        status, out, _ = run(["--path", "items", "--json"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "[1,2.5]\n")

    def test_repeated_path_uses_the_last_one(self):
        status, out, _ = run(["-p", "user.name", "--path", "ok"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "true\n")

    def test_options_may_follow_the_file(self):
        status, out, _ = run(["--path", "ok"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "true\n")

    def test_unknown_option(self):
        status, _, err = run(["--nope"])
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            "Error: unknown option '--nope'.\n"
            "Try 'jsonread --help' for more information.\n",
        )

    def test_missing_path_value(self):
        status, _, err = run(["--path"])
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            "Error: option '--path' requires a value.\n"
            "Try 'jsonread --help' for more information.\n",
        )

    def test_two_input_files(self):
        status, _, err = run(["a.json", "b.json"])
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            "Error: expected at most one input file, got 2.\n"
            "Try 'jsonread --help' for more information.\n",
        )

    def test_invalid_path_is_a_usage_error_before_input_is_read(self):
        status, _, err = run(["--path", "a..b"])
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            "Error: invalid path 'a..b': empty key at position 3.\n"
            "Try 'jsonread --help' for more information.\n",
        )

    def test_empty_path(self):
        status, _, err = run(["--path", ""])
        self.assertEqual(status, 2)
        self.assertIn("Error: invalid path '': the path must not be empty.", err)

    def test_missing_key_exits_2_without_help_hint(self):
        status, _, err = run(["--path", "user.age"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(err, 'Error: path \'user.age\': key "age" was not found.\n')

    def test_index_out_of_range_exits_2(self):
        status, _, err = run(["--path", "items[9]"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            "Error: path 'items[9]': index 9 is out of range (array length 2).\n",
        )

    def test_wrong_type_exits_2(self):
        status, _, err = run(["--path", "user.name.x"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            'Error: path \'user.name.x\': cannot look up key "x" on a value of type string.\n',
        )

    def test_json_error_wins_over_a_missing_path(self):
        status, _, err = run(["--path", "user.age"], b"{bad}")
        self.assertEqual(status, 3)
        self.assertIn("Error: line 1, column 2:", err)


if __name__ == "__main__":
    unittest.main()
