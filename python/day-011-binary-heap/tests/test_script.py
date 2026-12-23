"""Tests for script decoding, line splitting and parsing."""

from __future__ import annotations

import unittest

from heapops.errors import InputError, ScriptError
from heapops.script import (
    STDIN_NAME,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"push a 1\n", "s"), "push a 1\n")

    def test_korean_and_emoji(self) -> None:
        text = "push 안녕 👋\n"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "s"), text)

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfsize\n", "s"), "size\n")

    def test_second_bom_kept(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfsize", "s"), "\ufeffsize")

    def test_invalid_utf8_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"size\n\xff", "s.heap")
        self.assertEqual(str(caught.exception), "'s.heap' is not valid UTF-8 (byte offset 5).")

    def test_invalid_overlong_and_surrogate(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"\xc0\xaf", "<stdin>")
        self.assertEqual(
            str(caught.exception), "'<stdin>' is not valid UTF-8 (byte offset 0)."
        )
        with self.assertRaises(InputError):
            decode_utf8(b"\xed\xa0\x80", "<stdin>")
        with self.assertRaises(InputError):
            decode_utf8(b"\xf4\x90\x80\x80", "<stdin>")

    def test_invalid_offset_after_multibyte(self) -> None:
        data = "push 안녕 👋\n".encode("utf-8") + b"\x80"
        offset = len(data) - 1
        with self.assertRaises(InputError) as caught:
            decode_utf8(data, "s")
        self.assertEqual(str(caught.exception), f"'s' is not valid UTF-8 (byte offset {offset}).")


class SplitLinesTests(unittest.TestCase):
    def test_lf_crlf_cr(self) -> None:
        self.assertEqual(split_lines("a\nb\r\nc\rd"), ["a", "b", "c", "d"])

    def test_trailing_terminator_no_extra_line(self) -> None:
        self.assertEqual(split_lines("a\n"), ["a"])
        self.assertEqual(split_lines("a\r\n"), ["a"])
        self.assertEqual(split_lines("a\r"), ["a"])

    def test_empty_text(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_blank_lines_kept(self) -> None:
        self.assertEqual(split_lines("\n\na\n\n"), ["", "", "a", ""])

    def test_lone_cr_before_lf_is_one_break(self) -> None:
        self.assertEqual(split_lines("a\r\n\r\nb"), ["a", "", "b"])


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t ", 2))
        self.assertIsNone(parse_line("# comment", 3))
        self.assertIsNone(parse_line("   # indented comment", 4))

    def test_push(self) -> None:
        op = parse_line("push key value", 1)
        self.assertEqual((op.kind, op.line, op.column, op.key, op.value), ("push", 1, 1, "key", "value"))

    def test_tabs_and_spaces_separate(self) -> None:
        op = parse_line(" \t push\t a \t b  ", 3)
        self.assertEqual((op.kind, op.line, op.column, op.key, op.value), ("push", 3, 4, "a", "b"))

    def test_zero_argument_commands(self) -> None:
        for command in ("pop", "peek", "size", "empty", "clear", "sort", "dump"):
            op = parse_line(command, 1)
            self.assertEqual((op.kind, op.column), (command, 1))
            self.assertIsNone(op.key)

    def test_one_argument_commands(self) -> None:
        for command in ("contains", "delete"):
            op = parse_line(f"{command} k", 2)
            self.assertEqual((op.kind, op.line, op.column, op.key), (command, 2, 1, "k"))
            self.assertIsNone(op.value)

    def test_hash_inside_token_is_kept(self) -> None:
        op = parse_line("push a#b value#1", 1)
        self.assertEqual((op.key, op.value), ("a#b", "value#1"))

    def test_equals_inside_push_tokens_kept(self) -> None:
        op = parse_line("push a=b c=d=e", 1)
        self.assertEqual((op.key, op.value), ("a=b", "c=d=e"))

    def test_build_pairs(self) -> None:
        op = parse_line("build a=1 b=2", 1)
        self.assertEqual(op.kind, "build")
        self.assertEqual(op.pairs, [("a", "1"), ("b", "2")])

    def test_build_splits_at_first_equals(self) -> None:
        op = parse_line("build a=b=c x=", 1)
        self.assertEqual(op.pairs, [("a", "b=c"), ("x", "")])

    def test_build_empty_value_allowed(self) -> None:
        op = parse_line("build a=", 1)
        self.assertEqual(op.pairs, [("a", "")])

    def test_build_equals_in_value(self) -> None:
        op = parse_line("build key=a=b", 1)
        self.assertEqual(op.pairs, [("key", "a=b")])

    def test_build_requires_an_argument(self) -> None:
        for line, column in (("build", 6), ("build   ", 6), ("  build\t", 8)):
            with self.assertRaises(ScriptError) as caught:
                parse_line(line, 1)
            self.assertEqual(caught.exception.line, 1)
            self.assertEqual(caught.exception.column, column)
            self.assertEqual(caught.exception.message, "build requires at least one argument.")

    def test_build_invalid_entry_missing_equals(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("build a=1 bad b=2", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 11))
        self.assertEqual(exc.message, "invalid build entry 'bad': expected KEY=VALUE.")

    def test_build_invalid_entry_empty_key(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("build a=1 =value", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 11))
        self.assertEqual(exc.message, "invalid build entry '=value': expected KEY=VALUE.")

    def test_build_error_column_after_korean_entry(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("build 안녕=세상 잘못", 1)
        self.assertEqual(caught.exception.column, 13)

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  insert a 1", 2)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (2, 3))
        self.assertEqual(exc.message, "unknown command 'insert'.")

    def test_unknown_command_with_unicode(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  \t명령", 1)
        self.assertEqual(caught.exception.column, 4)
        self.assertEqual(caught.exception.message, "unknown command '명령'.")

    def test_push_missing_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("push a", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 5))
        self.assertEqual(exc.message, "push requires two arguments.")

    def test_contains_missing_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  contains", 1)
        exc = caught.exception
        self.assertEqual(exc.column, 11)
        self.assertEqual(exc.message, "contains requires an argument.")

    def test_unexpected_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("size extra", 1)
        exc = caught.exception
        self.assertEqual((exc.column, exc.message), (6, "unexpected argument 'extra'."))
        with self.assertRaises(ScriptError) as caught:
            parse_line("push a b c", 1)
        exc = caught.exception
        self.assertEqual((exc.column, exc.message), (10, "unexpected argument 'c'."))
        with self.assertRaises(ScriptError) as caught:
            parse_line("push a b c d", 1)
        exc = caught.exception
        self.assertEqual((exc.column, exc.message), (10, "unexpected argument 'c'."))

    def test_unexpected_argument_column_after_korean(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("contains 안녕 여분", 1)
        self.assertEqual(caught.exception.column, 13)
        self.assertEqual(caught.exception.message, "unexpected argument '여분'.")

    def test_zero_argument_command_with_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("pop 1", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '1'.")


class ParseScriptTests(unittest.TestCase):
    def test_multiple_lines(self) -> None:
        source = Source("s.heap", ["# comment", "push a 1", "", "  pop  ", "size"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["push", "pop", "size"])
        self.assertEqual([op.line for op in ops], [2, 4, 5])

    def test_first_error_stops_parse(self) -> None:
        source = Source("s.heap", ["bogus", "also bogus"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 1)

    def test_empty_script(self) -> None:
        self.assertEqual(parse_script(Source("s.heap", [])), [])


if __name__ == "__main__":
    unittest.main()
