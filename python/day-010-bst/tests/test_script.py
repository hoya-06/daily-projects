"""Tests for strict UTF-8 decoding, line splitting and script parsing."""

from __future__ import annotations

import unittest

from bstops.errors import InputError, ScriptError
from bstops.script import (
    decode_utf8,
    parse_line,
    parse_script,
    split_lines,
    Source,
)


class DecodeUtf8Tests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"insert a 1\n", "x"), "insert a 1\n")

    def test_korean_and_emoji(self) -> None:
        text = "insert 안녕 세상\ninsert 👋 반가워\n"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "x"), text)

    def test_one_leading_bom_is_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfdump\n", "x"), "dump\n")

    def test_second_bom_is_kept(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfdump\n", "x"), "\ufeffdump\n")

    def test_bom_only(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf", "x"), "")

    def test_invalid_byte_offset_zero(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"\xff\n", "script.bst")
        self.assertEqual(
            str(caught.exception),
            "'script.bst' is not valid UTF-8 (byte offset 0).",
        )

    def test_invalid_byte_offset_after_korean(self) -> None:
        data = "insert 안녕 세상\n".encode("utf-8") + b"\x80\n"
        offset = len("insert 안녕 세상\n".encode("utf-8"))
        with self.assertRaises(InputError) as caught:
            decode_utf8(data, "<stdin>")
        self.assertEqual(
            str(caught.exception),
            f"'<stdin>' is not valid UTF-8 (byte offset {offset}).",
        )

    def test_invalid_truncated_sequence(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"a\xea\xb0", "x")
        self.assertIn("byte offset 1", str(caught.exception))

    def test_invalid_surrogate_and_overlong(self) -> None:
        for data in (b"\xed\xa0\x80", b"\xc0\xaf", b"\xf4\x90\x80\x80", b"\xc3\x28"):
            with self.assertRaises(InputError):
                decode_utf8(data, "x")

    def test_valid_nul_byte_survives(self) -> None:
        self.assertEqual(decode_utf8(b"insert a\x00b v\n", "x"), "insert a\x00b v\n")


class SplitLinesTests(unittest.TestCase):
    def test_lf(self) -> None:
        self.assertEqual(split_lines("a\nb\n"), ["a", "b"])

    def test_trailing_newline_adds_no_empty_line(self) -> None:
        self.assertEqual(split_lines("a\n"), ["a"])

    def test_crlf(self) -> None:
        self.assertEqual(split_lines("a\r\nb\r\n"), ["a", "b"])

    def test_bare_cr(self) -> None:
        self.assertEqual(split_lines("a\rb\r"), ["a", "b"])

    def test_mixed_endings(self) -> None:
        self.assertEqual(split_lines("a\r\nb\rc\nd"), ["a", "b", "c", "d"])

    def test_no_final_newline(self) -> None:
        self.assertEqual(split_lines("a\nb"), ["a", "b"])

    def test_empty_text(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_only_newlines(self) -> None:
        self.assertEqual(split_lines("\n\r\n\r"), ["", "", ""])

    def test_blank_line_between_commands(self) -> None:
        self.assertEqual(split_lines("a\n\nb\n"), ["a", "", "b"])


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t  ", 2))
        self.assertIsNone(parse_line("# comment", 3))
        self.assertIsNone(parse_line("   # indented comment", 4))
        self.assertIsNone(parse_line("#", 5))

    def test_insert_with_tabs(self) -> None:
        op = parse_line("\t insert\tkey\tvalue ", 1)
        self.assertEqual((op.kind, op.line, op.column), ("insert", 1, 3))
        self.assertEqual((op.key, op.value), ("key", "value"))

    def test_all_zero_argument_commands(self) -> None:
        for command in ("min", "max", "height", "size", "empty", "clear", "dump"):
            op = parse_line(command, 7)
            self.assertEqual(op.kind, command)
            self.assertEqual(op.line, 7)
            self.assertEqual(op.column, 1)
            self.assertIsNone(op.key)
            self.assertIsNone(op.value)

    def test_one_argument_commands(self) -> None:
        for command in ("search", "contains", "delete", "predecessor", "successor"):
            op = parse_line(f"{command} k1", 2)
            self.assertEqual((op.kind, op.key, op.value), (command, "k1", None))

    def test_traversal_orders(self) -> None:
        for order in ("inorder", "preorder", "postorder", "level"):
            op = parse_line(f"traversal {order}", 1)
            self.assertEqual((op.kind, op.key), ("traversal", order))

    def test_invalid_traversal_order_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  traversal sideways", 4)
        error = caught.exception
        self.assertEqual((error.line, error.column), (4, 13))
        self.assertEqual(
            error.message,
            "invalid traversal order 'sideways': expected inorder, preorder, postorder or level.",
        )

    def test_traversal_extra_argument_beats_order_check(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("traversal sideways extra", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'extra'.")
        self.assertEqual(caught.exception.column, 20)

    def test_between(self) -> None:
        op = parse_line("between a z", 1)
        self.assertEqual((op.kind, op.key, op.value), ("between", "a", "z"))

    def test_hash_inside_token_is_kept(self) -> None:
        op = parse_line("insert #tag a#b", 1)
        self.assertEqual((op.key, op.value), ("#tag", "a#b"))

    def test_unknown_command_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  bogus a", 3)
        error = caught.exception
        self.assertEqual((error.line, error.column), (3, 3))
        self.assertEqual(error.message, "unknown command 'bogus'.")

    def test_unknown_command_in_korean_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("   한글명령 a", 1)
        self.assertEqual(caught.exception.column, 4)
        self.assertEqual(caught.exception.message, "unknown command '한글명령'.")

    def test_missing_two_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  insert", 2)
        error = caught.exception
        self.assertEqual((error.line, error.column), (2, 9))
        self.assertEqual(error.message, "insert requires two arguments.")

    def test_missing_one_of_two_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("between a", 1)
        self.assertEqual(caught.exception.message, "between requires two arguments.")
        self.assertEqual(caught.exception.column, 8)

    def test_missing_one_argument(self) -> None:
        for command in ("search", "contains", "delete", "predecessor", "successor"):
            with self.assertRaises(ScriptError) as caught:
                parse_line(f"{command}   ", 5)
            self.assertEqual(caught.exception.message, f"{command} requires an argument.")
            self.assertEqual(caught.exception.column, 1 + len(command))

    def test_missing_traversal_order(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("traversal", 1)
        self.assertEqual(caught.exception.message, "traversal requires an argument.")

    def test_extra_argument_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("insert a b c", 1)
        error = caught.exception
        self.assertEqual(error.message, "unexpected argument 'c'.")
        self.assertEqual(error.column, 12)

    def test_extra_argument_after_korean(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("insert 가나 다라 마바", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '마바'.")
        self.assertEqual(caught.exception.column, 14)

    def test_extra_argument_on_zero_argument_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("size  x", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'x'.")
        self.assertEqual(caught.exception.column, 7)


class ParseScriptTests(unittest.TestCase):
    def test_skips_blanks_and_comments_and_keeps_order(self) -> None:
        source = Source("s.bst", ["# hi", "insert b 2", "", "  ", "insert a 1", "size"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["insert", "insert", "size"])
        self.assertEqual([op.line for op in ops], [2, 5, 6])

    def test_first_error_stops_the_parse(self) -> None:
        source = Source("s.bst", ["size", "bogus", "also bogus"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 1))

    def test_empty_source(self) -> None:
        self.assertEqual(parse_script(Source("s.bst", [])), [])

    def test_line_numbers_follow_source_including_comments(self) -> None:
        source = Source("s.bst", ["# 1", "", "size", "  badcmd"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 4)


if __name__ == "__main__":
    unittest.main()
