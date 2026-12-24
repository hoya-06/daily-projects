"""Tests for strict UTF-8 decoding, line splitting and script parsing."""

from __future__ import annotations

import unittest

from trieops.errors import InputError, ScriptError
from trieops.script import (
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_ascii_passthrough(self) -> None:
        self.assertEqual(decode_utf8(b"insert cat\n", "a"), "insert cat\n")

    def test_leading_bom_is_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfinsert a", "a"), "insert a")

    def test_only_one_bom_is_dropped(self) -> None:
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfinsert a", "a"),
            "\ufeffinsert a",
        )

    def test_bom_inside_text_is_kept(self) -> None:
        self.assertEqual(decode_utf8(b"a\xef\xbb\xbfb", "a"), "a\ufeffb")

    def test_invalid_utf8_reports_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"abc\xffdef", "script.trie")
        self.assertEqual(
            str(caught.exception),
            "'script.trie' is not valid UTF-8 (byte offset 3).",
        )

    def test_invalid_utf8_offset_counts_bytes_not_characters(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8("안".encode("utf-8") + b"\x80", "s")
        self.assertEqual(str(caught.exception), "'s' is not valid UTF-8 (byte offset 3).")

    def test_overlong_and_surrogate_rejected(self) -> None:
        for data in (b"\xc0\xaf", b"\xed\xa0\x80", b"\xf5\x80\x80\x80", b"\xe0\x80\x80"):
            with self.assertRaises(InputError):
                decode_utf8(data, "s")

    def test_truncated_sequence_at_end(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"ab\xe2\x82", "s")
        self.assertEqual(str(caught.exception), "'s' is not valid UTF-8 (byte offset 2).")


class SplitLinesTests(unittest.TestCase):
    def test_lf(self) -> None:
        self.assertEqual(split_lines("a\nb\n"), ["a", "b"])

    def test_crlf(self) -> None:
        self.assertEqual(split_lines("a\r\nb"), ["a", "b"])

    def test_bare_cr(self) -> None:
        self.assertEqual(split_lines("a\rb\r"), ["a", "b"])

    def test_mixed_terminators(self) -> None:
        self.assertEqual(split_lines("a\nb\r\nc\rd"), ["a", "b", "c", "d"])

    def test_empty_text(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_only_newline_creates_empty_line(self) -> None:
        self.assertEqual(split_lines("\n"), [""])
        self.assertEqual(split_lines("\n\n"), ["", ""])

    def test_no_extra_line_after_trailing_terminator(self) -> None:
        self.assertEqual(split_lines("a\n"), ["a"])
        self.assertEqual(split_lines("a\r\n"), ["a"])
        self.assertEqual(split_lines("a\r"), ["a"])


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        for text in ("", "   ", "\t\t", "  # comment", "#", "\t# x"):
            self.assertIsNone(parse_line(text, 1))

    def test_inline_hash_is_part_of_token(self) -> None:
        op = parse_line("insert a#b", 1)
        self.assertIsNotNone(op)
        assert op is not None
        self.assertEqual(op.word, "a#b")

    def test_every_unary_command(self) -> None:
        for command in (
            "insert",
            "contains",
            "startsWith",
            "count",
            "delete",
            "keys",
            "longestPrefix",
        ):
            op = parse_line(f"{command} word", 2)
            self.assertEqual(op, Op(kind=command, line=2, column=1, word="word"))

    def test_zero_argument_commands(self) -> None:
        for command in ("size", "nodes", "height", "empty", "clear", "dump"):
            op = parse_line(f"{command}", 3)
            self.assertEqual(op, Op(kind=command, line=3, column=1))

    def test_build_collects_every_word(self) -> None:
        op = parse_line("build a b c", 1)
        assert op is not None
        self.assertEqual(op.kind, "build")
        self.assertEqual(op.words, ["a", "b", "c"])
        self.assertEqual(op.line, 1)
        self.assertEqual(op.column, 1)

    def test_tabs_and_spaces_separate_tokens(self) -> None:
        op = parse_line(" \t insert \t 안녕 ", 4)
        assert op is not None
        self.assertEqual((op.kind, op.word, op.line), ("insert", "안녕", 4))

    def test_command_column_with_leading_blanks(self) -> None:
        op = parse_line("\t  contains x", 1)
        assert op is not None
        self.assertEqual(op.column, 4)

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("frobnicate a", 5)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (5, 1, "unknown command 'frobnicate'."),
        )

    def test_unknown_command_column_counts_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line(" \t안녕 x", 1)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (1, 3, "unknown command '안녕'."),
        )

    def test_missing_argument_reports_column_after_command(self) -> None:
        for command in ("insert", "contains", "startsWith", "count", "delete", "keys", "longestPrefix"):
            with self.assertRaises(ScriptError) as caught:
                parse_line(f"  {command}", 2)
            self.assertEqual(
                (caught.exception.line, caught.exception.column, caught.exception.message),
                (2, 3 + len(command), f"{command} requires an argument."),
            )

    def test_missing_argument_column_after_unicode_command(self) -> None:
        # Unknown commands fail first; check a Korean command name is unknown at its start.
        with self.assertRaises(ScriptError) as caught:
            parse_line("안녕", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (1, "unknown command '안녕'."),
        )

    def test_extra_argument_points_at_extra_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("contains cat dog", 7)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (7, 14, "unexpected argument 'dog'."),
        )

    def test_extra_argument_column_with_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("size 안녕", 1)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (1, 6, "unexpected argument '안녕'."),
        )

    def test_zero_argument_command_rejects_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("height 3", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '3'.")

    def test_build_requires_an_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  build", 3)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (3, 8, "build requires at least one argument."),
        )

    def test_column_counts_code_points_before_extra_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("contains 안녕 hi", 1)
        # c-o-n-t-a-i-n-s(8) space(9) 안(10) 녕(11) space(12) h(13)
        self.assertEqual(caught.exception.column, 13)


class ParseScriptTests(unittest.TestCase):
    def test_parses_all_lines_in_order(self) -> None:
        source = Source(
            "s",
            [
                "# comment",
                "",
                "insert a",
                "  insert b",
                "keys a",
                "\tsize",
            ],
        )
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["insert", "insert", "keys", "size"])
        self.assertEqual([op.line for op in ops], [3, 4, 5, 6])

    def test_first_error_stops_parse(self) -> None:
        source = Source("s", ["insert a", "bogus", "insert b", "oops"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual((caught.exception.line, caught.exception.message), (2, "unknown command 'bogus'."))

    def test_empty_script(self) -> None:
        self.assertEqual(parse_script(Source("s", [])), [])


if __name__ == "__main__":
    unittest.main()
