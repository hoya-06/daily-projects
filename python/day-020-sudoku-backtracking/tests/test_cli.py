"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import json
import tempfile
import unittest
from pathlib import Path

from sudokuops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from sudokuops.errors import UsageError

EASY = "530070000600195000098000060800060003400803001700020006060000280000419005000080079"
SOLVED = "534678912672195348198342567859761423426853791713924856961537284287419635345286179"


def run_cli(args, stdin_bytes=b""):
    out = io.StringIO()
    err = io.StringIO()
    status = main(args, stdin=io.BytesIO(stdin_bytes), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class ParseArgsTests(unittest.TestCase):
    def test_defaults(self) -> None:
        options = parse_args([])
        self.assertEqual(options.file, "-")
        self.assertFalse(options.as_json)
        self.assertFalse(options.as_stats)
        self.assertFalse(options.want_help)

    def test_json_and_stats_flags(self) -> None:
        self.assertTrue(parse_args(["--json"]).as_json)
        self.assertTrue(parse_args(["--stats"]).as_stats)

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.sd", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.sd", True))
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

    def test_unknown_option(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--bogus"])
        self.assertEqual(str(caught.exception), "unknown option '--bogus'.")

    def test_short_unknown_option(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["-v"])
        self.assertEqual(str(caught.exception), "unknown option '-v'.")

    def test_too_many_files(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["a.sd", "b.sd"])
        self.assertEqual(str(caught.exception), "expected at most one input file, got 2.")

    def test_json_and_stats_conflict(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--json", "--stats"])
        self.assertEqual(
            str(caught.exception),
            "options '--json' and '--stats' cannot be used together.",
        )


class RunTests(unittest.TestCase):
    def test_help(self) -> None:
        status, out, err = run_cli(["--help"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)
        self.assertEqual(err, "")

    def test_help_short(self) -> None:
        status, out, err = run_cli(["-h"])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, USAGE)

    def test_usage_error(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\n"
            "Try 'sudokuops --help' for more information.\n",
        )

    def test_stdin_run(self) -> None:
        status, out, err = run_cli(
            [], f"puzzle {EASY}\ncandidates 0 2\nsolve\n".encode()
        )
        self.assertEqual(status, EXIT_OK)
        self.assertTrue(out.startswith("[1, 2, 4]\n+-------+-------+-------+\n"))
        self.assertIn("| 5 3 4 | 6 7 8 | 9 1 2 |\n", out)
        self.assertEqual(err, "")

    def test_stdin_dash(self) -> None:
        status, out, err = run_cli(["-"], b"set 0 0 5\nunset 0 0\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "")
        self.assertEqual(err, "")

    def test_empty_input(self) -> None:
        status, out, err = run_cli([], b"")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_file_run(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "p.sd"
            path.write_text(f"puzzle {EASY}\ncount\n", encoding="utf-8")
            status, out, err = run_cli([str(path)])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "1 (exact)\n")
            self.assertEqual(err, "")

    def test_stats_output(self) -> None:
        status, out, err = run_cli(
            ["--stats"], f"puzzle {EASY}\nsolve\ncount 1\n".encode()
        )
        self.assertEqual(status, EXIT_OK)
        lines = out.splitlines()
        self.assertEqual(lines[0], "operations            3")
        self.assertEqual(lines[1], "solves                1")
        self.assertEqual(lines[2], "counts                1")
        self.assertEqual(lines[8], "givenCount            30")
        self.assertEqual(lines[9], "emptyCells            51")
        self.assertEqual(lines[10], "lastSolution          " + SOLVED)
        self.assertEqual(err, "")

    def test_json_output(self) -> None:
        status, out, err = run_cli(
            ["--json"], f"puzzle {EASY}\nsolve\n".encode()
        )
        self.assertEqual(status, EXIT_OK)
        data = json.loads(out)
        self.assertEqual(data["operations"], 2)
        self.assertEqual(data["lastSolution"], SOLVED)
        self.assertEqual(data["givenCount"], 30)
        self.assertEqual(err, "")

    def test_bom_and_crlf_and_bare_cr(self) -> None:
        for data in (
            b"\xef\xbb\xbfset 0 0 5\r\nsolve\r\n",
            b"set 0 0 5\rsolve\r",
        ):
            with self.subTest(data=data):
                status, out, err = run_cli(["--stats"], data)
                self.assertEqual(status, EXIT_OK)
                self.assertIn("givenCount            1\n", out)
                self.assertEqual(err, "")

    def test_script_error_stdin(self) -> None:
        status, out, err = run_cli([], b"set 0 0 5\nset 0 0 5\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 2, column 1: a given is already set at (0, 0).\n",
        )

    def test_script_error_file_name(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "bad.sd"
            path.write_text("solve\nclear x\n", encoding="utf-8")
            status, out, err = run_cli([str(path)])
            self.assertEqual(status, EXIT_ERROR)
            self.assertEqual(out, "")
            self.assertEqual(
                err,
                f"Error: {path}: line 2, column 7: unexpected argument 'x'.\n",
            )

    def test_syntax_error_beats_earlier_runtime_error(self) -> None:
        status, out, err = run_cli([], b"set 0 0 5\nset 0 0 5\nbogus\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("line 3, column 1: unknown command 'bogus'.", err)

    def test_invalid_utf8_exit_3(self) -> None:
        status, out, err = run_cli([], b"set 0 0 5\n\xff\n")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, "Error: '<stdin>' is not valid UTF-8 (byte offset 10).\n"
        )

    def test_missing_file_exit_3(self) -> None:
        status, out, err = run_cli(["no-such-file.sd"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith("Error: cannot read 'no-such-file.sd': "))
        self.assertTrue(err.endswith("\n"))

    def test_directory_input_exit_3(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            status, out, err = run_cli([directory])
            self.assertEqual(status, EXIT_INPUT)
            self.assertEqual(out, "")
            self.assertTrue(err.startswith(f"Error: cannot read '{directory}': "))


if __name__ == "__main__":
    unittest.main()
