"""End-to-end tests for the command line, its messages and exit statuses."""

from __future__ import annotations

import io
import json
import os
import tempfile
import unittest

from unidiff.cli import EXIT_DIFF, EXIT_INPUT, EXIT_SAME, EXIT_USAGE, USAGE, main


class CliTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self._folder = tempfile.TemporaryDirectory()
        self.folder = self._folder.name
        self.old_path = self.write("old.txt", "a\nb\nc\n")
        self.new_path = self.write("new.txt", "a\nX\nc\n")
        self.same_path = self.write("same.txt", "a\nb\nc\n")

    def tearDown(self) -> None:
        self._folder.cleanup()

    def write(self, name: str, text: str) -> str:
        path = os.path.join(self.folder, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as handle:
            handle.write(text.encode("utf-8"))
        return path

    def write_bytes(self, name: str, data: bytes) -> str:
        path = os.path.join(self.folder, name)
        with open(path, "wb") as handle:
            handle.write(data)
        return path

    def run_cli(self, args, stdin_bytes: bytes = b""):
        out = io.StringIO()
        err = io.StringIO()
        status = main(args, io.BytesIO(stdin_bytes), out, err)
        return status, out.getvalue(), err.getvalue()


class HelpAndUsageTests(CliTestCase):
    def test_help_long_option(self) -> None:
        status, out, err = self.run_cli(["--help"])
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_short_option(self) -> None:
        status, out, err = self.run_cli(["-h"])
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_works_before_files_validation(self) -> None:
        status, out, _ = self.run_cli(["--help", "only-one"])
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, USAGE)

    def test_usage_text_lists_options(self) -> None:
        self.assertIn("Usage: unidiff [options] OLD NEW", USAGE)
        self.assertIn("-U, --context N", USAGE)
        self.assertIn("--json", USAGE)
        self.assertIn("--stats", USAGE)
        self.assertIn("Exit status: 0 no differences, 1 differences found, 2 usage error,", USAGE)

    def test_no_arguments(self) -> None:
        status, out, err = self.run_cli([])
        self.assertEqual(status, EXIT_USAGE)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: expected two input files, got 0.\n"
            "Try 'unidiff --help' for more information.\n",
        )

    def test_one_file(self) -> None:
        status, _, err = self.run_cli([self.old_path])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("Error: expected two input files, got 1.", err)

    def test_three_files(self) -> None:
        status, _, err = self.run_cli([self.old_path, self.new_path, self.same_path])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("Error: expected two input files, got 3.", err)

    def test_unknown_option(self) -> None:
        status, _, err = self.run_cli(["--colour", self.old_path, self.new_path])
        self.assertEqual(status, EXIT_USAGE)
        self.assertTrue(err.startswith("Error: unknown option '--colour'.\n"))
        self.assertIn("Try 'unidiff --help' for more information.", err)

    def test_unknown_short_option(self) -> None:
        status, _, err = self.run_cli(["-x", self.old_path, self.new_path])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("Error: unknown option '-x'.", err)

    def test_missing_context_value_short(self) -> None:
        status, _, err = self.run_cli([self.old_path, self.new_path, "-U"])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("Error: option '-U' requires a value.", err)

    def test_missing_context_value_long(self) -> None:
        status, _, err = self.run_cli([self.old_path, self.new_path, "--context"])
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("Error: option '--context' requires a value.", err)

    def test_invalid_context_words(self) -> None:
        for value in ("abc", "-1", "+1", "1.5", "1 2", " 3"):
            with self.subTest(value=value):
                status, _, err = self.run_cli(
                    ["--context", value, self.old_path, self.new_path]
                )
                self.assertEqual(status, EXIT_USAGE)
                self.assertIn(
                    f"Error: invalid context length '{value}': "
                    "expected a non-negative integer.",
                    err,
                )

    def test_invalid_context_with_equals_empty(self) -> None:
        status, _, err = self.run_cli(
            ["--context=", self.old_path, self.new_path]
        )
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn("Error: invalid context length '': expected a non-negative integer.", err)

    def test_invalid_context_too_large(self) -> None:
        status, _, err = self.run_cli(
            ["--context=1000001", self.old_path, self.new_path]
        )
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn(
            "Error: invalid context length '1000001': expected a non-negative integer.",
            err,
        )

    def test_json_and_stats_cannot_be_combined(self) -> None:
        status, _, err = self.run_cli(
            ["--json", "--stats", self.old_path, self.new_path]
        )
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn(
            "Error: options '--json' and '--stats' cannot be used together.", err
        )

    def test_both_files_stdin_is_a_usage_error(self) -> None:
        status, _, err = self.run_cli(["-", "-"], b"a\n")
        self.assertEqual(status, EXIT_USAGE)
        self.assertIn(
            "Error: only one input may be read from standard input.", err
        )


class DiffOutputTests(CliTestCase):
    def test_differences_exit_one_and_print_diff(self) -> None:
        status, out, err = self.run_cli([self.old_path, self.new_path])
        self.assertEqual(status, EXIT_DIFF)
        self.assertEqual(err, "")
        self.assertEqual(
            out,
            f"--- {self.old_path}\n"
            f"+++ {self.new_path}\n"
            "@@ -1,3 +1,3 @@\n"
            " a\n"
            "-b\n"
            "+X\n"
            " c\n",
        )

    def test_identical_files_exit_zero_and_print_nothing(self) -> None:
        status, out, err = self.run_cli([self.old_path, self.same_path])
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, "")
        self.assertEqual(err, "")

    def test_stats_exits_one_on_differences(self) -> None:
        status, out, err = self.run_cli(["--stats", self.old_path, self.new_path])
        self.assertEqual(status, EXIT_DIFF)
        self.assertEqual(err, "")
        self.assertIn("identical     no\n", out)
        self.assertIn("added         1\n", out)
        self.assertIn("removed       1\n", out)
        self.assertIn("hunks         1\n", out)
        self.assertIn("  hunk 1  @@ -1,3 +1,3 @@  added 1 removed 1\n", out)

    def test_stats_exits_zero_when_identical(self) -> None:
        status, out, _ = self.run_cli(["--stats", self.old_path, self.same_path])
        self.assertEqual(status, EXIT_SAME)
        self.assertIn("identical     yes\n", out)
        self.assertIn("hunks         0\n", out)

    def test_json_exits_one_on_differences(self) -> None:
        status, out, err = self.run_cli(["--json", self.old_path, self.new_path])
        self.assertEqual(status, EXIT_DIFF)
        self.assertEqual(err, "")
        document = json.loads(out)
        self.assertFalse(document["identical"])
        self.assertEqual(document["added"], 1)
        self.assertEqual(document["removed"], 1)
        self.assertEqual(document["hunkCount"], 1)

    def test_json_exits_zero_when_identical(self) -> None:
        status, out, _ = self.run_cli(["--json", self.old_path, self.same_path])
        self.assertEqual(status, EXIT_SAME)
        document = json.loads(out)
        self.assertTrue(document["identical"])
        self.assertEqual(document["hunks"], [])

    def test_context_zero_short_option(self) -> None:
        status, out, _ = self.run_cli(["-U", "0", self.old_path, self.new_path])
        self.assertEqual(status, EXIT_DIFF)
        self.assertEqual(
            out,
            f"--- {self.old_path}\n"
            f"+++ {self.new_path}\n"
            "@@ -2,1 +2,1 @@\n"
            "-b\n"
            "+X\n",
        )

    def test_context_option_forms_agree(self) -> None:
        results = [
            self.run_cli(["-U", "1", self.old_path, self.new_path])[1],
            self.run_cli(["--context", "1", self.old_path, self.new_path])[1],
            self.run_cli(["--context=1", self.old_path, self.new_path])[1],
        ]
        self.assertEqual(results[0], results[1])
        self.assertEqual(results[1], results[2])

    def test_options_may_follow_files(self) -> None:
        status, out, _ = self.run_cli([self.old_path, self.new_path, "--stats"])
        self.assertEqual(status, EXIT_DIFF)
        self.assertIn("oldLines      3\n", out)

    def test_double_dash_ends_options(self) -> None:
        weird = self.write("-odd.txt", "a\nb\nc\n")
        # Named with a leading dash inside a folder, passed after "--" via a
        # relative name would also work; here the path itself is absolute.
        status, out, _ = self.run_cli(["--stats", "--", self.old_path, weird])
        self.assertEqual(status, EXIT_SAME)
        self.assertIn("identical     yes\n", out)

    def test_double_dash_then_dash_is_stdin(self) -> None:
        status, out, _ = self.run_cli(
            ["--", "-", self.new_path], b"a\nb\nc\n"
        )
        self.assertEqual(status, EXIT_DIFF)
        self.assertTrue(out.startswith("--- <stdin>\n"))

    def test_crlf_and_lf_files_are_identical(self) -> None:
        crlf = self.write("crlf.txt", "a\r\nb\r\nc\r\n")
        status, out, _ = self.run_cli([self.old_path, crlf])
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, "")

    def test_bom_is_ignored(self) -> None:
        bom = self.write_bytes("bom.txt", b"\xef\xbb\xbfa\nb\nc\n")
        status, out, _ = self.run_cli([self.old_path, bom])
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, "")

    def test_no_newline_marker_in_cli_output(self) -> None:
        no_newline = self.write("nonewline.txt", "a\nb\nc")
        status, out, _ = self.run_cli([self.old_path, no_newline])
        self.assertEqual(status, EXIT_DIFF)
        self.assertIn("-c\n+c\n\\ No newline at end of file\n", out)

    def test_korean_content_and_names(self) -> None:
        old = self.write("옛.txt", "안녕\n")
        new = self.write("새.txt", "반가워\n")
        status, out, _ = self.run_cli(["--json", old, new])
        self.assertEqual(status, EXIT_DIFF)
        document = json.loads(out)
        self.assertTrue(document["old"].endswith("옛.txt"))
        self.assertTrue(document["new"].endswith("새.txt"))


class StdinTests(CliTestCase):
    def test_stdin_as_old_file(self) -> None:
        status, out, err = self.run_cli(["-", self.new_path], b"a\nb\nc\n")
        self.assertEqual(status, EXIT_DIFF)
        self.assertEqual(err, "")
        self.assertTrue(out.startswith("--- <stdin>\n"))
        self.assertIn("-b\n+X\n", out)

    def test_stdin_as_new_file(self) -> None:
        status, out, _ = self.run_cli([self.old_path, "-"], b"a\nX\nc\n")
        self.assertEqual(status, EXIT_DIFF)
        self.assertIn(f"+++ <stdin>\n", out)

    def test_stdin_identical(self) -> None:
        status, out, _ = self.run_cli([self.old_path, "-"], b"a\nb\nc\n")
        self.assertEqual(status, EXIT_SAME)
        self.assertEqual(out, "")

    def test_stdin_in_stats_shows_name(self) -> None:
        status, out, _ = self.run_cli(["--stats", "-", self.new_path], b"a\nb\nc\n")
        self.assertEqual(status, EXIT_DIFF)
        self.assertIn("old           <stdin>\n", out)

    def test_stdin_invalid_utf8(self) -> None:
        status, out, err = self.run_cli(["-", self.new_path], b"a\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: '<stdin>' is not valid UTF-8 (byte offset 2).\n",
        )


class InputErrorTests(CliTestCase):
    def test_missing_old_file(self) -> None:
        missing = os.path.join(self.folder, "missing.txt")
        status, out, err = self.run_cli([missing, self.new_path])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith(f"Error: cannot read '{missing}': "))
        self.assertIn("No such file or directory", err)
        self.assertNotIn("Try 'unidiff --help'", err)

    def test_missing_new_file(self) -> None:
        missing = os.path.join(self.folder, "missing.txt")
        status, _, err = self.run_cli([self.old_path, missing])
        self.assertEqual(status, EXIT_INPUT)
        self.assertIn(f"cannot read '{missing}'", err)

    def test_invalid_utf8_file(self) -> None:
        bad = self.write_bytes("bad.txt", b"a\nb\xff\n")
        status, out, err = self.run_cli([self.old_path, bad])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            f"Error: '{bad}' is not valid UTF-8 (byte offset 3).\n",
        )

    def test_too_large_inputs(self) -> None:
        old = self.write(
            "big-old.txt", "".join(f"old-{i}\n" for i in range(4001))
        )
        new = self.write(
            "big-new.txt", "".join(f"new-{i}\n" for i in range(4000))
        )
        status, out, err = self.run_cli([old, new])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: comparison needs an LCS table of 16012002 cells "
            "(limit 16000000).\n",
        )

    def test_read_error_names_the_first_missing_file(self) -> None:
        missing = os.path.join(self.folder, "first.txt")
        status, _, err = self.run_cli([missing, self.old_path])
        self.assertEqual(status, EXIT_INPUT)
        self.assertIn(f"'{missing}'", err)


if __name__ == "__main__":
    unittest.main()
