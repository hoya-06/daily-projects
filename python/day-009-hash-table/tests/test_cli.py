"""End-to-end tests for the command line, its messages and exit statuses."""

from __future__ import annotations

import io
import json
import os
import tempfile
import unittest

from hashops.cli import EXIT_ERROR, EXIT_INPUT, EXIT_OK, USAGE, main


class CliTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self._folder = tempfile.TemporaryDirectory()
        self.folder = self._folder.name
        self.script = self.write("ops.ht", "put a 1\nput b 2\nget a\n")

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
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_short_option(self) -> None:
        status, out, err = self.run_cli(["-h"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_wins_over_invalid_strategy(self) -> None:
        status, out, _ = self.run_cli(["--help", "--strategy", "nope"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_usage_lists_options_and_commands(self) -> None:
        self.assertIn("Usage: hashops [options] [FILE]", USAGE)
        self.assertIn("-s, --strategy NAME", USAGE)
        self.assertIn("-c, --capacity N", USAGE)
        self.assertIn("--stats", USAGE)
        self.assertIn("--json", USAGE)
        self.assertIn("put K V, get K, delete K, has K, hash K", USAGE)
        self.assertIn("Exit status: 0 success, 2 usage or script error,", USAGE)

    def test_unknown_option(self) -> None:
        status, out, err = self.run_cli(["--nope"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--nope'.\n"
            "Try 'hashops --help' for more information.\n",
        )

    def test_too_many_files(self) -> None:
        status, _, err = self.run_cli(["a.ht", "b.ht"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: expected at most one input file, got 2.\n"
            "Try 'hashops --help' for more information.\n",
        )

    def test_stats_and_json_conflict(self) -> None:
        status, _, err = self.run_cli(["--stats", "--json", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: options '--json' and '--stats' cannot be used together.\n"
            "Try 'hashops --help' for more information.\n",
        )

    def test_conflict_wins_over_missing_file(self) -> None:
        status, _, err = self.run_cli(["--json", "--stats", "does-not-exist.ht"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("cannot be used together", err)

    def test_strategy_missing_value(self) -> None:
        status, _, err = self.run_cli(["--strategy"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: option '--strategy' requires a value.", err)

    def test_capacity_missing_value(self) -> None:
        status, _, err = self.run_cli(["--capacity"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: option '--capacity' requires a value.", err)

    def test_invalid_strategy(self) -> None:
        status, _, err = self.run_cli(["--strategy", "tree", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn(
            "Error: invalid strategy 'tree': expected 'chaining' or 'probing'.",
            err,
        )

    def test_invalid_strategy_equals_form(self) -> None:
        status, _, err = self.run_cli(["--strategy=CHAINING", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: invalid strategy 'CHAINING'", err)

    def test_invalid_capacity_values(self) -> None:
        for value in ["0", "1", "2", "3", "5", "6", "7", "9", "100", "abc", "-4", "+8",
                      "1.5", "1048577", "2097152", "99999999999999999999", " 4", ""]:
            with self.subTest(value=value):
                status, out, err = self.run_cli([f"--capacity={value}", self.script])
                self.assertEqual(status, EXIT_ERROR)
                self.assertEqual(out, "")
                self.assertEqual(
                    err,
                    f"Error: invalid capacity '{value}': expected a power of two "
                    "between 4 and 1048576.\n"
                    "Try 'hashops --help' for more information.\n",
                )

    def test_valid_capacities(self) -> None:
        for value in ["4", "8", "16", "1024", "1048576", "08"]:
            with self.subTest(value=value):
                status, _, err = self.run_cli(["--capacity", value, "--stats", self.script])
                self.assertEqual(status, EXIT_OK, err)

    def test_double_dash_ends_options(self) -> None:
        status, out, _ = self.run_cli(["--stats", "--", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertIn("strategy", out)

    def test_repeated_strategy_last_wins(self) -> None:
        status, out, _ = self.run_cli(
            ["--strategy", "chaining", "--strategy", "probing", "--stats", self.script]
        )
        self.assertEqual(status, EXIT_OK)
        self.assertTrue(out.startswith("strategy        probing\n"))

    def test_short_options(self) -> None:
        status, out, _ = self.run_cli(["-s", "probing", "-c", "16", "--stats", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertIn("strategy        probing\n", out)
        self.assertIn("capacity        16\n", out)


class RunTests(CliTestCase):
    def test_default_output(self) -> None:
        status, out, err = self.run_cli([self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_default_strategy_is_chaining(self) -> None:
        status, out, _ = self.run_cli(["--stats", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertTrue(out.startswith("strategy        chaining\n"))

    def test_probing_output(self) -> None:
        status, out, _ = self.run_cli(["--strategy", "probing", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")

    def test_stats_output(self) -> None:
        status, out, err = self.run_cli(["--stats", "--strategy=probing", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(err, "")
        self.assertTrue(out.startswith("strategy        probing\n"))
        self.assertIn("maxChain        -\n", out)
        self.assertIn("entries         [a=1, b=2]\n", out)

    def test_json_output(self) -> None:
        status, out, err = self.run_cli(["--json", "--strategy", "chaining", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(err, "")
        parsed = json.loads(out)
        self.assertEqual(parsed["strategy"], "chaining")
        self.assertEqual(
            parsed["entries"],
            [{"key": "a", "value": "1"}, {"key": "b", "value": "2"}],
        )

    def test_options_after_file(self) -> None:
        status, out, _ = self.run_cli([self.script, "--json"])
        self.assertEqual(status, EXIT_OK)
        self.assertIn('"strategy": "chaining"', out)

    def test_stdin_default(self) -> None:
        status, out, err = self.run_cli([], b"put a 1\nget a\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "1\n")
        self.assertEqual(err, "")

    def test_stdin_dash(self) -> None:
        status, out, _ = self.run_cli(["-"], b"size\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "0\n")

    def test_stdin_stats_error_names_stdin(self) -> None:
        status, out, err = self.run_cli(["--stats"], b"get missing\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 1, column 1: key 'missing' not found.\n",
        )

    def test_script_error_uses_file_name(self) -> None:
        path = self.write("bad.ht", "put a 1\n  put onlykey\n")
        status, out, err = self.run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            f"Error: {path}: line 2, column 6: put requires two arguments.\n",
        )

    def test_runtime_error_prints_no_stdout(self) -> None:
        path = self.write("late.ht", "put a 1\nget a\nget nope\n")
        status, out, err = self.run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("line 3, column 1: key 'nope' not found.", err)

    def test_missing_file_exit_3(self) -> None:
        missing = os.path.join(self.folder, "missing.ht")
        status, out, err = self.run_cli([missing])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, f"Error: cannot read '{missing}': No such file or directory\n"
        )

    def test_invalid_utf8_exit_3(self) -> None:
        path = self.write_bytes("bad.ht", b"put a 1\n\xff\n")
        status, out, err = self.run_cli([path])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, f"Error: '{path}' is not valid UTF-8 (byte offset 8).\n"
        )

    def test_stdin_invalid_utf8_exit_3(self) -> None:
        status, out, err = self.run_cli([], b"\xed\xa0\x80\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 0).\n"
        )

    def test_crlf_and_bom_file(self) -> None:
        path = self.write_bytes(
            "crlf.ht", b"\xef\xbb\xbfput a 1\r\nput b 2\rdump\r\n"
        )
        status, out, err = self.run_cli(["--strategy", "probing", path])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(err, "")
        self.assertEqual(out, "4: a=1\n5: b=2\n")


if __name__ == "__main__":
    unittest.main()
