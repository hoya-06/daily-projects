"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from huffops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from huffops.errors import UsageError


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
        options = parse_args(["script.huff", "--stats"])
        self.assertEqual((options.file, options.as_stats), ("script.huff", True))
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
            parse_args(["a.huff", "b.huff"])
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

    def test_short_help(self) -> None:
        status, out, err = run_cli(["-h"])
        self.assertEqual((status, out, err), (EXIT_OK, USAGE, ""))

    def test_usage_error(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\n"
            "Try 'huffops --help' for more information.\n",
        )

    def test_usage_conflict(self) -> None:
        status, out, err = run_cli(["--json", "--stats"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertIn("cannot be used together", err)

    def test_stdin_default(self) -> None:
        status, out, err = run_cli([], b"text abracadabra\nbuild\nencode\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "01101110100010101101110\n")
        self.assertEqual(err, "")

    def test_stdin_dash(self) -> None:
        status, out, err = run_cli(["-"], b"text ab\nbuild\ncodes\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "a (U+0061, freq=1): 0\nb (U+0062, freq=1): 1\n")

    def test_stats_flag(self) -> None:
        status, out, err = run_cli(["--stats"], b"text ab\nbuild\nencode\n")
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out.splitlines()[0], "operations            3")
        self.assertIn("lastCodeLength        2", out)
        self.assertEqual(err, "")

    def test_json_flag(self) -> None:
        status, out, err = run_cli(["--json"], b"text ab\nbuild\nencode\n")
        self.assertEqual(status, EXIT_OK)
        self.assertIn('"lastCodeLength": 2', out)
        self.assertEqual(err, "")

    def test_json_without_encode_has_null(self) -> None:
        status, out, err = run_cli(["--json"], b"text ab\nbuild\n")
        self.assertEqual(status, EXIT_OK)
        self.assertIn('"lastCodeLength": null', out)

    def test_file_argument(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "script.huff")
            with open(path, "wb") as handle:
                handle.write(b"text ab\nbuild\nencode\n")
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_OK)
            self.assertEqual(out, "01\n")
            self.assertEqual(err, "")

    def test_missing_file(self) -> None:
        status, out, err = run_cli(["no-such-file.huff"])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith("Error: cannot read 'no-such-file.huff': "))
        self.assertTrue(err.endswith("\n"))

    def test_directory_as_script(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            status, out, err = run_cli([directory])
            self.assertEqual(status, EXIT_INPUT)
            self.assertEqual(out, "")
            self.assertTrue(err.startswith(f"Error: cannot read '{directory}': "))

    def test_invalid_utf8_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "bad.huff")
            with open(path, "wb") as handle:
                handle.write(b"text a\nbuild\n\xff")
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_INPUT)
            self.assertEqual(out, "")
            self.assertEqual(
                err, f"Error: '{path}' is not valid UTF-8 (byte offset 13).\n"
            )

    def test_script_syntax_error_has_file_line_column(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "bad.huff")
            with open(path, "wb") as handle:
                handle.write("text ab\n  bogus x\n".encode("utf-8"))
            status, out, err = run_cli([path])
            self.assertEqual(status, EXIT_ERROR)
            self.assertEqual(out, "")
            self.assertEqual(
                err, f"Error: {path}: line 2, column 3: unknown command 'bogus'.\n"
            )

    def test_script_runtime_error_has_position_and_no_partial_stdout(self) -> None:
        script = "text ab\nbuild\ncodes\nencode z\n".encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 4, column 1: "
            "symbol z (U+007A) is not in the frequency table.\n",
        )

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        script = "build\nbogus\n".encode("utf-8")
        status, out, err = run_cli([], script)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n"
        )

    def test_bom_and_crlf(self) -> None:
        script = b"\xef\xbb\xbftext ab\r\nbuild\r\nencode\r\n"
        status, out, err = run_cli([], script)
        self.assertEqual((status, out, err), (EXIT_OK, "01\n", ""))

    def test_bare_cr(self) -> None:
        script = b"text ab\rbuild\rencode\r"
        status, out, err = run_cli([], script)
        self.assertEqual((status, out, err), (EXIT_OK, "01\n", ""))

    def test_missing_final_newline(self) -> None:
        status, out, err = run_cli([], b"text ab\nbuild\nencode")
        self.assertEqual((status, out, err), (EXIT_OK, "01\n", ""))

    def test_empty_input(self) -> None:
        status, out, err = run_cli([], b"")
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_unicode_round_trip_via_cli(self) -> None:
        status, out, err = run_cli(
            [], "text 가나가👋\ue000가\nbuild\nencode\n".encode("utf-8")
        )
        self.assertEqual((status, err), (EXIT_OK, ""))
        bits = out.strip()
        status2, out2, err2 = run_cli(
            [], f"text 가나가👋\ue000가\nbuild\ndecode {bits}\n".encode("utf-8")
        )
        self.assertEqual(status2, EXIT_OK)
        self.assertEqual(out2, "가나가👋\ue000가\n")
        self.assertEqual(err2, "")

    def test_embedded_nul_round_trip_via_cli(self) -> None:
        script = b"text a\x00a\nbuild\ncodes\nencode\n"
        status, out, err = run_cli([], script)
        self.assertEqual((status, err), (EXIT_OK, ""))
        bits = out.splitlines()[-1]
        status2, out2, err2 = run_cli([], b"text a\x00a\nbuild\ndecode " + bits.encode("utf-8") + b"\n")
        self.assertEqual(status2, EXIT_OK)
        self.assertEqual(out2, "a\x00a\n")


if __name__ == "__main__":
    unittest.main()
