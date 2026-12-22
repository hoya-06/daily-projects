"""Tests for the command-line front end: arguments, runs, exit statuses."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from bstops.cli import USAGE, EXIT_ERROR, EXIT_INPUT, EXIT_OK, main, parse_args
from bstops.errors import UsageError


def run_cli(args, stdin_bytes=b""):
    out = io.StringIO()
    err = io.StringIO()
    status = main(args, stdin=io.BytesIO(stdin_bytes), stdout=out, stderr=err)
    return status, out.getvalue(), err.getvalue()


class ParseArgsTests(unittest.TestCase):
    def test_defaults(self) -> None:
        options = parse_args([])
        self.assertEqual(options.file, "-")
        self.assertEqual(options.variant, "plain")
        self.assertFalse(options.as_json)
        self.assertFalse(options.as_stats)
        self.assertFalse(options.want_help)

    def test_variant_long_and_equals(self) -> None:
        self.assertEqual(parse_args(["--variant", "avl"]).variant, "avl")
        self.assertEqual(parse_args(["--variant=avl"]).variant, "avl")
        self.assertEqual(parse_args(["-v", "avl"]).variant, "avl")

    def test_options_after_file_and_double_dash(self) -> None:
        options = parse_args(["script.bst", "--stats", "--variant=avl"])
        self.assertEqual((options.file, options.variant, options.as_stats), ("script.bst", "avl", True))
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
            parse_args(["--variant", "splay"])
        self.assertEqual(
            str(caught.exception), "invalid variant 'splay': expected 'plain' or 'avl'."
        )

    def test_invalid_variant_case_sensitive(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--variant", "AVL"])
        self.assertEqual(
            str(caught.exception), "invalid variant 'AVL': expected 'plain' or 'avl'."
        )

    def test_variant_empty_equals(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--variant="])
        self.assertEqual(
            str(caught.exception), "invalid variant '': expected 'plain' or 'avl'."
        )

    def test_too_many_files(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["a.bst", "b.bst", "c.bst"])
        self.assertEqual(
            str(caught.exception), "expected at most one input file, got 3."
        )

    def test_json_and_stats_conflict(self) -> None:
        with self.assertRaises(UsageError) as caught:
            parse_args(["--json", "--stats"])
        self.assertEqual(
            str(caught.exception),
            "options '--json' and '--stats' cannot be used together.",
        )

    def test_last_variant_wins(self) -> None:
        self.assertEqual(parse_args(["-v", "avl", "-v", "plain"]).variant, "plain")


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
        self.assertTrue(USAGE.startswith("Usage: bstops [options] [FILE]\n"))
        self.assertIn("  -v, --variant NAME  tree variant: plain (default) or avl\n", USAGE)

    def test_basic_file_run(self) -> None:
        path = self.write("basic.bst", b"insert b 2\ninsert a 1\nsearch b\nsize\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out, err), (EXIT_OK, "2\n2\n", ""))

    def test_avl_file_run(self) -> None:
        path = self.write(
            "rot.bst", b"insert c 3\ninsert b 2\ninsert a 1\ntraversal preorder\n"
        )
        status, out, _ = run_cli(["--variant", "avl", path])
        self.assertEqual(status, EXIT_OK)
        self.assertEqual(out, "[b, a, c]\n")
        status, out, _ = run_cli(["--variant=plain", path])
        self.assertEqual(out, "[c, b, a]\n")

    def test_stdin_default_and_dash(self) -> None:
        data = b"insert x 9\nsearch x\n"
        for args in ([], ["-"]):
            status, out, err = run_cli(args, data)
            self.assertEqual((status, out, err), (EXIT_OK, "9\n", ""))

    def test_options_after_file(self) -> None:
        path = self.write("opts.bst", b"insert a 1\n")
        status, out, _ = run_cli([path, "--stats"])
        self.assertEqual(status, EXIT_OK)
        self.assertIn("variant               plain\n", out)

    def test_crlf_cr_bom_input(self) -> None:
        path = self.write("eol.bst", b"\xef\xbb\xbfinsert b 2\r\ninsert a 1\rsize\n")
        status, out, err = run_cli([path])
        self.assertEqual((status, out, err), (EXIT_OK, "2\n", ""))

    def test_script_error_message_format(self) -> None:
        path = self.write("err.bst", b"insert a 1\n  search nope\n")
        status, out, err = run_cli([path])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err, f"Error: {path}: line 2, column 3: key 'nope' not found.\n"
        )

    def test_script_error_names_stdin(self) -> None:
        status, out, err = run_cli([], b"delete ghost\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 1, column 1: key 'ghost' not found.\n")

    def test_syntax_error_beats_earlier_runtime_error(self) -> None:
        status, out, err = run_cli([], b"search ghost\nbogus\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: <stdin>: line 2, column 1: unknown command 'bogus'.\n")

    def test_failed_run_prints_nothing_on_stdout(self) -> None:
        status, out, err = run_cli([], b"insert a 1\nsize\nsearch ghost\nsize\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertTrue(err.startswith("Error: <stdin>: line 3, column 1:"))

    def test_runtime_error_position_after_korean(self) -> None:
        data = "insert 안녕 세상\n\t search 없는키\n".encode("utf-8")
        status, out, err = run_cli([], data)
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err, "Error: <stdin>: line 2, column 3: key '없는키' not found.\n"
        )

    def test_usage_error_format(self) -> None:
        status, out, err = run_cli(["--bogus"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: unknown option '--bogus'.\nTry 'bstops --help' for more information.\n",
        )

    def test_invalid_variant_usage_error(self) -> None:
        status, _, err = run_cli(["--variant", "tree"])
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(
            err,
            "Error: invalid variant 'tree': expected 'plain' or 'avl'.\n"
            "Try 'bstops --help' for more information.\n",
        )

    def test_missing_file(self) -> None:
        missing = os.path.join(self.dir, "missing.bst")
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
        path = self.write("bad.bst", b"insert a 1\n\xff\n")
        status, out, err = run_cli([path])
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(
            err, f"Error: '{path}' is not valid UTF-8 (byte offset 11).\n"
        )

    def test_invalid_utf8_stdin(self) -> None:
        status, out, err = run_cli([], b"size\n\x80")
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(out, "")
        self.assertEqual(err, "Error: '<stdin>' is not valid UTF-8 (byte offset 5).\n")

    def test_invalid_utf8_offset_after_korean(self) -> None:
        data = "insert 안녕 세상\n".encode("utf-8") + b"\xea\xb0"
        offset = len("insert 안녕 세상\n".encode("utf-8"))
        status, _, err = run_cli([], data)
        self.assertEqual(status, EXIT_INPUT)
        self.assertEqual(
            err, f"Error: '<stdin>' is not valid UTF-8 (byte offset {offset}).\n"
        )

    def test_stats_mode(self) -> None:
        status, out, err = run_cli(["--stats", "--variant", "avl"], b"insert b 2\ninsert a 1\n")
        self.assertEqual((status, err), (EXIT_OK, ""))
        self.assertIn("variant               avl\n", out)
        self.assertIn("rotations             0\n", out)

    def test_json_mode(self) -> None:
        status, out, err = run_cli(["--json"], b"insert b 2\ninsert a 1\n")
        self.assertEqual((status, err), (EXIT_OK, ""))
        self.assertTrue(out.startswith("{\n"))
        self.assertIn('  "variant": "plain",\n', out)
        self.assertTrue(out.endswith("}\n"))

    def test_missing_file_with_stats_still_input_error(self) -> None:
        status, _, err = run_cli(["--stats", os.path.join(self.dir, "none.bst")])
        self.assertEqual(status, EXIT_INPUT)
        self.assertIn("cannot read", err)

    def test_unknown_traversal_order_error(self) -> None:
        status, out, err = run_cli([], b"insert a 1\ntraversal bfs\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertEqual(
            err,
            "Error: <stdin>: line 2, column 11: invalid traversal order 'bfs': "
            "expected inorder, preorder, postorder or level.\n",
        )

    def test_empty_stdin_is_success(self) -> None:
        status, out, err = run_cli([])
        self.assertEqual((status, out, err), (EXIT_OK, "", ""))

    def test_json_stats_conflict_has_no_side_effects(self) -> None:
        status, out, err = run_cli(["--json", "--stats"], b"insert a 1\n")
        self.assertEqual(status, EXIT_ERROR)
        self.assertEqual(out, "")
        self.assertIn("cannot be used together", err)


if __name__ == "__main__":
    unittest.main()
