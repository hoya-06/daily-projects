"""End-to-end tests for the command line, its messages and exit statuses."""

from __future__ import annotations

import io
import json
import os
import tempfile
import unittest

from dequeops.cli import EXIT_ERROR, EXIT_INPUT, EXIT_OK, USAGE, main


class CliTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self._folder = tempfile.TemporaryDirectory()
        self.folder = self._folder.name
        self.script = self.write("ops.dq", "push_back a\npush_back b\npop_front\n")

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

    def test_help_wins_over_invalid_backend(self) -> None:
        status, out, _ = self.run_cli(["--help", "--backend", "nope"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_usage_lists_options_and_commands(self) -> None:
        self.assertIn("Usage: dequeops [options] [FILE]", USAGE)
        self.assertIn("-b, --backend NAME", USAGE)
        self.assertIn("-c, --capacity N", USAGE)
        self.assertIn("--stats", USAGE)
        self.assertIn("--json", USAGE)
        self.assertIn("Exit status: 0 success, 2 usage or script error,", USAGE)

    def test_unknown_option(self) -> None:
        status, out, err = self.run_cli(["--nope"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--nope'.\n"
            "Try 'dequeops --help' for more information.\n",
        )

    def test_too_many_files(self) -> None:
        status, _, err = self.run_cli(["a.dq", "b.dq"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: expected at most one input file, got 2.\n"
            "Try 'dequeops --help' for more information.\n",
        )

    def test_invalid_backend(self) -> None:
        status, _, err = self.run_cli(["--backend", "stack", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: invalid backend 'stack': expected 'array' or 'list'.\n"
            "Try 'dequeops --help' for more information.\n",
        )

    def test_backend_equals_form(self) -> None:
        status, out, err = self.run_cli(["--backend=list", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "a\n")
        self.assertEqual(err, "")

    def test_backend_missing_value(self) -> None:
        status, _, err = self.run_cli(["--backend"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: option '--backend' requires a value.\n"
            "Try 'dequeops --help' for more information.\n",
        )

    def test_backend_short_missing_value(self) -> None:
        status, _, err = self.run_cli(["-b"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: option '-b' requires a value.\n", err)

    def test_invalid_capacity_zero(self) -> None:
        status, _, err = self.run_cli(["--capacity", "0", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: invalid capacity '0': expected a positive integer.\n"
            "Try 'dequeops --help' for more information.\n",
        )

    def test_invalid_capacity_negative(self) -> None:
        status, _, err = self.run_cli(["--capacity=-3", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: invalid capacity '-3': expected a positive integer.", err)

    def test_invalid_capacity_letters(self) -> None:
        status, _, err = self.run_cli(["-c", "abc", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: invalid capacity 'abc': expected a positive integer.", err)

    def test_invalid_capacity_too_large(self) -> None:
        status, _, err = self.run_cli(["--capacity", "1000001", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn(
            "Error: invalid capacity '1000001': expected a positive integer.", err
        )

    def test_capacity_missing_value(self) -> None:
        status, _, err = self.run_cli(["-c"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("Error: option '-c' requires a value.", err)

    def test_stats_and_json_together(self) -> None:
        status, _, err = self.run_cli(["--stats", "--json", self.script])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn(
            "Error: options '--json' and '--stats' cannot be used together.", err
        )

    def test_double_dash_ends_options(self) -> None:
        dash_file = self.write("-weird.dq", "size\n")
        status, out, _ = self.run_cli(["--", dash_file])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "0\n")


class ScriptRunTests(CliTestCase):
    def test_file_output(self) -> None:
        status, out, err = self.run_cli([self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "a\n")
        self.assertEqual(err, "")

    def test_stats_mode(self) -> None:
        status, out, err = self.run_cli(["--stats", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(err, "")
        self.assertIn("backend         array\n", out)
        self.assertIn("operations      3\n", out)

    def test_list_backend_stats_mode(self) -> None:
        status, out, _ = self.run_cli(["--backend", "list", "--stats", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertIn("backend         list\n", out)
        self.assertIn("nodes           1\n", out)

    def test_json_mode(self) -> None:
        status, out, err = self.run_cli(["--json", self.script])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(err, "")
        parsed = json.loads(out)
        self.assertEqual(parsed["backend"], "array")
        self.assertEqual(parsed["size"], 1)
        self.assertEqual(parsed["contents"], ["b"])

    def test_options_after_file(self) -> None:
        status, out, _ = self.run_cli([self.script, "--backend", "list"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "a\n")

    def test_stdin_by_default(self) -> None:
        status, out, err = self.run_cli([], b"push_back x\ndump\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[x]\n")
        self.assertEqual(err, "")

    def test_stdin_with_dash(self) -> None:
        status, out, _ = self.run_cli(["-"], b"size\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "0\n")

    def test_empty_stdin_succeeds_with_no_output(self) -> None:
        status, out, err = self.run_cli([])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "")
        self.assertEqual(err, "")

    def test_capacity_option(self) -> None:
        status, out, err = self.run_cli(
            ["--capacity", "2", "--stats"], b"push_back a\npush_back b\n"
        )
        self.assertEqual(status, EXIT_OK)
        self.assertIn("limit           2\n", out)
        self.assertIn("capacity        2\n", out)

    def test_capacity_exceeded_via_stdin(self) -> None:
        status, out, err = self.run_cli(
            ["-c", "2"], b"push_back a\npush_back b\npush_back c\n"
        )
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 3, column 1: push_back exceeds the capacity of 2.\n",
        )

    def test_runtime_error_prints_position_and_no_output(self) -> None:
        status, out, err = self.run_cli([], b"dump\n  pop_front\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 2, column 3: pop_front on an empty deque.\n",
        )

    def test_syntax_error_prints_file_position(self) -> None:
        path = self.write("bad.dq", "dump\n\n  push_back\n")
        status, out, err = self.run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            f"Error: {path}: line 3, column 12: push_back requires an argument.\n",
        )

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        status, _, err = self.run_cli([], b"pop_front\nbogus\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n"
        )

    def test_crlf_and_bom_file(self) -> None:
        path = self.write_bytes(
            "crlf.dq", b"\xef\xbb\xbfpush_back a\r\npush_front b\rdump"
        )
        status, out, _ = self.run_cli([path])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[b, a]\n")

    def test_korean_column_in_error(self) -> None:
        status, _, err = self.run_cli(
            [], "push_back 가나다 다라\n".encode("utf-8")
        )
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: <stdin>: line 1, column 15: unexpected argument '다라'.\n",
        )


class InputErrorTests(CliTestCase):
    def test_missing_file(self) -> None:
        missing = os.path.join(self.folder, "missing.dq")
        status, out, err = self.run_cli([missing])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, f"Error: cannot read '{missing}': No such file or directory\n"
        )

    def test_invalid_utf8_file(self) -> None:
        path = self.write_bytes("bad.dq", b"dump\n\xc3\x28\n")
        status, out, err = self.run_cli([path])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, f"Error: '{path}' is not valid UTF-8 (byte offset 5).\n"
        )

    def test_invalid_utf8_stdin(self) -> None:
        status, out, err = self.run_cli([], b"dump\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 5).\n")
