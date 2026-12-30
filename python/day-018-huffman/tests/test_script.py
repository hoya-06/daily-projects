"""Tests for script decoding, line splitting and parsing."""

from __future__ import annotations

import unittest

from huffops.errors import InputError, ScriptError
from huffops.script import (
    MAX_FREQUENCY,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    split_lines,
)


def parse(text: str):
    return parse_script(Source("<test>", split_lines(text)))


class DecodeTests(unittest.TestCase):
    def test_valid_utf8(self) -> None:
        self.assertEqual(decode_utf8("가👋".encode("utf-8"), "<t>"), "가👋")

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbftext a\n", "<t>"), "text a\n")
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbftext a", "<t>"), "\ufefftext a"
        )

    def test_invalid_utf8_reports_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"abc\xff", "script.huff")
        self.assertEqual(
            str(caught.exception),
            "'script.huff' is not valid UTF-8 (byte offset 3).",
        )
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"\xed\xa0\x80", "s")
        self.assertEqual(str(caught.exception), "'s' is not valid UTF-8 (byte offset 0).")

    def test_embedded_nul_is_valid(self) -> None:
        self.assertEqual(decode_utf8(b"text a\x00b", "<t>"), "text a\x00b")


class SplitLinesTests(unittest.TestCase):
    def test_lf_crlf_bare_cr(self) -> None:
        self.assertEqual(split_lines("a\nb\r\nc\rd"), ["a", "b", "c", "d"])

    def test_trailing_terminator_no_extra_line(self) -> None:
        self.assertEqual(split_lines("a\n"), ["a"])
        self.assertEqual(split_lines("a\r\n"), ["a"])
        self.assertEqual(split_lines("a\r"), ["a"])
        self.assertEqual(split_lines(""), [])
        self.assertEqual(split_lines("\n"), [""])

    def test_blank_lines_kept(self) -> None:
        self.assertEqual(split_lines("a\n\nb\n\n"), ["a", "", "b", ""])


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comments_ignored(self) -> None:
        for line in ("", "   ", "\t\t", "# comment", "   # indented", "#"):
            self.assertIsNone(parse_line(line, 1))

    def test_comment_marker_only_whole_line(self) -> None:
        op = parse_line("text #tag", 1)
        self.assertEqual(op.kind, "text")
        self.assertEqual(op.args, ["#tag"])

    def test_all_zero_argument_commands(self) -> None:
        for command in ("clearText", "build", "codes", "tree", "dump", "clear"):
            op = parse_line(command, 3)
            self.assertEqual(op.kind, command)
            self.assertEqual(op.args, [])
            self.assertEqual(op.line, 3)
            self.assertEqual(op.column, 1)

    def test_optional_argument_commands(self) -> None:
        for command in ("text", "encode", "decode"):
            without = parse_line("  " + command, 1)
            self.assertEqual(without.kind, command)
            self.assertEqual(without.args, [])
            self.assertEqual(without.column, 3)
            with_arg = parse_line(command + " abc", 1)
            self.assertEqual(with_arg.args, ["abc"])

    def test_string_tokens_are_verbatim(self) -> None:
        op = parse_line('text ""', 1)
        self.assertEqual(op.args, ['""'])
        op = parse_line("text 가👋\ue000", 1)
        self.assertEqual(op.args, ["가👋\ue000"])
        op = parse_line("decode 0101", 1)
        self.assertEqual(op.args, ["0101"])

    def test_tabs_and_spaces_separate(self) -> None:
        op = parse_line("\ttext\t\tab\t", 1)
        self.assertEqual((op.kind, op.args, op.column), ("text", ["ab"], 2))

    def test_decimal_columns_count_code_points(self) -> None:
        op = parse_line("  freq 가 3", 1)
        self.assertEqual(op.column, 3)
        self.assertEqual(op.symbol, ord("가"))
        self.assertEqual(op.freq, 3)

    def test_freq_parses_unicode_and_nul_symbols(self) -> None:
        self.assertEqual(parse_line("freq 👋 5", 1).symbol, 0x1F44B)
        self.assertEqual(parse_line("freq \ue000 5", 1).symbol, 0xE000)
        self.assertEqual(parse_line("freq \x00 5", 1).symbol, 0)
        self.assertEqual(parse_line("freq a 0007", 1).freq, 7)
        self.assertEqual(parse_line(f"freq a {MAX_FREQUENCY}", 1).freq, MAX_FREQUENCY)

    def test_freq_symbol_must_be_one_code_point(self) -> None:
        for token in ("ab", "\x00a", "가나"):
            with self.assertRaises(ScriptError) as caught:
                parse_line(f"freq {token} 2", 4)
            error = caught.exception
            self.assertEqual(error.line, 4)
            self.assertEqual(error.column, 6)
            self.assertEqual(
                error.message,
                f"invalid symbol '{token}': expected a single code point.",
            )

    def test_freq_count_validation(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq a -1", 2)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 8, "invalid frequency '-1': expected a non-negative integer."),
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq a 1.5", 2)
        self.assertEqual(
            caught.exception.message,
            "invalid frequency '1.5': expected a non-negative integer.",
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq a 9223372036854775808", 2)
        self.assertEqual(
            caught.exception.message,
            "invalid frequency '9223372036854775808': exceeds 9223372036854775807.",
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq a x", 2)
        self.assertEqual(
            caught.exception.message,
            "invalid frequency 'x': expected a non-negative integer.",
        )

    def test_freq_count_column_after_unicode_symbol(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq 👋 -2", 1)
        self.assertEqual(caught.exception.column, 8)

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  bogus a", 5)
        self.assertEqual(caught.exception.line, 5)
        self.assertEqual(caught.exception.column, 3)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")

    def test_missing_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq a", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (5, "freq requires 2 arguments."),
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (5, "freq requires 2 arguments."),
        )

    def test_unexpected_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("build now", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (7, "unexpected argument 'now'."),
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("text a b", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (8, "unexpected argument 'b'."),
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("freq a 1 extra", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (10, "unexpected argument 'extra'."),
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("decode 01 10", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (11, "unexpected argument '10'."),
        )

    def test_parse_script_collects_ops(self) -> None:
        ops = parse("# c\ntext ab\n\nbuild\nencode a\ndecode 01\ncodes\ntree\ndump\nclear\n")
        self.assertEqual(
            [op.kind for op in ops],
            ["text", "build", "encode", "decode", "codes", "tree", "dump", "clear"],
        )
        self.assertEqual([op.line for op in ops], [2, 4, 5, 6, 7, 8, 9, 10])

    def test_parse_script_stops_at_first_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse("text ab\nbuild\nnope\ncodes\n")
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 1))

    def test_parse_empty_script(self) -> None:
        self.assertEqual(parse(""), [])
        self.assertEqual(parse("\n\n# only comments\n"), [])


if __name__ == "__main__":
    unittest.main()
