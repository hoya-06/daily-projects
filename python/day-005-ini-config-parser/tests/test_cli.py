"""The command line: options, streams, exit statuses and messages."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from iniconf.cli import USAGE, main

SAMPLE = b"name = demo\n[server]\nport = 8080\ndebug = true\n"
LAYER = b"[server]\nport = 9090\nworkers = 8\n"


def run(argv, data: bytes = b""):
    """Runs the CLI with *argv* and *data* on standard input."""
    out, err = io.StringIO(), io.StringIO()
    status = main(argv, stdin=io.BytesIO(data), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class TemporaryFiles:
    """Writes throwaway files into the system temporary directory."""

    def write_file(self, contents: bytes, name: str = "config.ini") -> str:
        handle, path = tempfile.mkstemp(suffix="-" + name)
        with os.fdopen(handle, "wb") as stream:
            stream.write(contents)
        self.addCleanup(os.remove, path)
        return path


class StdinTests(unittest.TestCase):
    def test_stdin_is_the_default_source(self):
        status, out, _ = run([], SAMPLE)
        self.assertEqual(status, 0)
        self.assertIn("source           <stdin>\n", out)

    def test_dash_means_stdin(self):
        status, out, _ = run(["-"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertIn("sections         1\n", out)

    def test_bom_on_stdin_is_ignored(self):
        status, out, _ = run([], b"\xef\xbb\xbfname = demo")
        self.assertEqual(status, 0)
        self.assertIn("keys             1\n", out)

    def test_invalid_utf8_names_the_byte_offset(self):
        status, _, err = run([], b"name = \xff")
        self.assertEqual(status, 3)
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 7).\n")

    def test_empty_input_is_a_valid_empty_configuration(self):
        status, out, _ = run([], b"")
        self.assertEqual(status, 0)
        self.assertIn("keys             0\n", out)


class UsageTests(unittest.TestCase):
    def test_help(self):
        status, out, err = run(["--help"])
        self.assertEqual(status, 0)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_short_help(self):
        status, out, _ = run(["-h"])
        self.assertEqual(status, 0)
        self.assertEqual(out, USAGE)

    def test_unknown_option(self):
        status, _, err = run(["--nope"])
        self.assertEqual(status, 2)
        self.assertEqual(err, "Error: unknown option '--nope'.\n"
                              "Try 'iniconf --help' for more information.\n")

    def test_two_input_files(self):
        status, _, err = run(["a.ini", "b.ini"])
        self.assertEqual(status, 2)
        self.assertEqual(err, "Error: expected at most one input file, got 2.\n"
                              "Try 'iniconf --help' for more information.\n")

    def test_get_without_a_value(self):
        status, _, err = run(["--get"])
        self.assertEqual(status, 2)
        self.assertEqual(err, "Error: option '--get' requires a value.\n"
                              "Try 'iniconf --help' for more information.\n")

    def test_override_without_a_value(self):
        status, _, err = run(["--override"])
        self.assertEqual(status, 2)
        self.assertEqual(err, "Error: option '--override' requires a value.\n"
                              "Try 'iniconf --help' for more information.\n")

    def test_stdin_cannot_be_an_override(self):
        status, _, err = run(["--override", "-"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(err, "Error: standard input cannot be used as an override file.\n"
                              "Try 'iniconf --help' for more information.\n")

    def test_double_dash_ends_options(self):
        status, _, err = run(["--", "--nope"])
        self.assertEqual(status, 3)
        self.assertTrue(err.startswith("Error: cannot read '--nope':"))

    def test_query_syntax_is_checked_before_input_is_read(self):
        status, _, err = run(["--get", "a..b"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(
            err,
            "Error: invalid query 'a..b': a section or key name is missing between "
            "two dots.\nTry 'iniconf --help' for more information.\n",
        )


class SummaryTests(TemporaryFiles, unittest.TestCase):
    def test_file_report(self):
        path = self.write_file(SAMPLE)
        status, out, _ = run([path])
        self.assertEqual(status, 0)
        self.assertIn(f"source           {path}\n", out)
        self.assertIn("section          [server] 2 keys\n", out)

    def test_json_report(self):
        path = self.write_file(SAMPLE)
        status, out, _ = run(["--json", path])
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("{\n"))
        self.assertIn(f'"sources": ["{path}"]', out)

    def test_override_file_changes_the_value(self):
        first = self.write_file(SAMPLE, "first.ini")
        second = self.write_file(LAYER, "second.ini")
        status, out, _ = run(["--override", second, first])
        self.assertEqual(status, 0)
        self.assertIn("overrides        1\n", out)
        self.assertIn("keys             4\n", out)

    def test_options_may_follow_the_file(self):
        path = self.write_file(SAMPLE)
        status, out, _ = run([path, "--json"])
        self.assertEqual(status, 0)
        self.assertTrue(out.startswith("{\n"))

    def test_missing_file(self):
        status, _, err = run(["no-such-file.ini"])
        self.assertEqual(status, 3)
        self.assertTrue(err.startswith("Error: cannot read 'no-such-file.ini': "))
        self.assertTrue(err.endswith("\n"))

    def test_a_parse_error_names_the_file_and_the_position(self):
        path = self.write_file(b"name = 1\nname = 2\n")
        status, _, err = run([path])
        self.assertEqual(status, 3)
        self.assertEqual(
            err,
            f'Error: {path}: line 2, column 1: duplicate key "name" in the global '
            "section.\n",
        )

    def test_a_second_layer_error_names_the_second_file(self):
        first = self.write_file(SAMPLE, "first.ini")
        second = self.write_file(b"[bad\n", "second.ini")
        status, _, err = run(["-o", second, first])
        self.assertEqual(status, 3)
        self.assertIn(f"{second}: line 1, column 1:", err)

    def test_an_input_error_wins_over_a_lookup_error(self):
        status, _, err = run(["--get", "nope", "no-such-file.ini"])
        self.assertEqual(status, 3)
        self.assertTrue(err.startswith("Error: cannot read 'no-such-file.ini':"))


class GetTests(TemporaryFiles, unittest.TestCase):
    def test_global_key(self):
        status, out, _ = run(["--get", "name"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "demo\n")

    def test_section_key(self):
        status, out, _ = run(["-g", "server.port"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "8080\n")

    def test_equals_form(self):
        status, out, _ = run(["--get=server.debug"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "true\n")

    def test_json_string_is_quoted(self):
        status, out, _ = run(["--get", "name", "--json"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, '"demo"\n')

    def test_json_boolean_is_bare(self):
        status, out, _ = run(["--json", "-g", "server.debug"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "true\n")

    def test_the_last_query_wins(self):
        status, out, _ = run(["-g", "name", "-g", "server.port"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "8080\n")

    def test_an_override_changes_the_selected_value(self):
        layer = self.write_file(LAYER, "layer.ini")
        status, out, _ = run(["-o", layer, "-g", "server.port"], SAMPLE)
        self.assertEqual(status, 0)
        self.assertEqual(out, "9090\n")

    def test_missing_key_exits_two_without_the_help_hint(self):
        status, _, err = run(["-g", "server.nope"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(
            err, 'Error: query \'server.nope\': section "server" has no key "nope".\n'
        )

    def test_missing_section_exits_two(self):
        status, _, err = run(["-g", "nope.key"], SAMPLE)
        self.assertEqual(status, 2)
        self.assertEqual(err, 'Error: query \'nope.key\': no section named "nope".\n')

    def test_a_value_with_a_newline_is_printed_as_it_is(self):
        status, out, _ = run(["-g", "note"], b'note = "a\\nb"\n')
        self.assertEqual(status, 0)
        self.assertEqual(out, "a\nb\n")

    def test_an_empty_query(self):
        status, _, err = run(["--get", ""], SAMPLE)
        self.assertEqual(status, 2)
        self.assertIn("Error: invalid query '': a query must not be empty.", err)


class SampleFileTests(unittest.TestCase):
    def test_the_shipped_sample_reports_and_selects(self):
        here = os.path.dirname(os.path.abspath(__file__))
        samples = os.path.join(here, "..", "samples")
        base = os.path.join(samples, "sample.ini")
        layer = os.path.join(samples, "sample.local.ini")
        status, out, _ = run([base])
        self.assertEqual(status, 0)
        self.assertIn("sections         3\n", out)
        status, out, _ = run(["-o", layer, "-g", "server.port", base])
        self.assertEqual(status, 0)
        self.assertEqual(out, "9090\n")


if __name__ == "__main__":
    unittest.main()
