"""Tests for reading scripts, decoding UTF-8 and parsing lines into ops."""

from __future__ import annotations

import unittest

from sudokuops.errors import InputError, ScriptError
from sudokuops.script import (
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    split_lines,
)

EASY = "530070000600195000098000060800060003400803001700020006060000280000419005000080079"
EMPTY81 = "0" * 81
DOT81 = "." * 81


class DecodeAndSplitTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"solve\n", "t"), "solve\n")

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfsolve\n", "t"), "solve\n")

    def test_double_bom_keeps_second(self) -> None:
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfsolve\n", "t"), "\ufeffsolve\n"
        )

    def test_invalid_utf8_reports_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"solve\n\xff", "script.sd")
        self.assertEqual(
            str(caught.exception),
            "'script.sd' is not valid UTF-8 (byte offset 6).",
        )

    def test_overlong_and_surrogate_rejected(self) -> None:
        for bad, offset in ((b"\xc0\xaf", 0), (b"a\xed\xa0\x80", 1), (b"ab\xf4\x90\x80\x80", 2)):
            with self.assertRaises(InputError) as caught:
                decode_utf8(bad, "n")
            self.assertEqual(
                str(caught.exception), f"'n' is not valid UTF-8 (byte offset {offset})."
            )

    def test_split_lines_terminators(self) -> None:
        self.assertEqual(split_lines("a\nb\r\nc\rd"), ["a", "b", "c", "d"])
        self.assertEqual(split_lines("a\n"), ["a"])
        self.assertEqual(split_lines(""), [])
        self.assertEqual(split_lines("\n\n"), ["", ""])
        self.assertEqual(split_lines("a\r\r\n"), ["a", ""])


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comments(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t ", 1))
        self.assertIsNone(parse_line("# comment", 1))
        self.assertIsNone(parse_line("  \t# indented", 1))

    def test_hash_after_command_is_a_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("solve # comment", 3)
        self.assertEqual(caught.exception.line, 3)
        self.assertEqual(caught.exception.column, 7)
        self.assertEqual(caught.exception.message, "unexpected argument '#'.")

    def test_commands_and_arity(self) -> None:
        self.assertEqual(parse_line("solve", 1), Op("solve", 1, 1))
        self.assertEqual(parse_line("dump", 1), Op("dump", 1, 1))
        self.assertEqual(parse_line("clear", 1), Op("clear", 1, 1))
        self.assertEqual(parse_line("  solve  \t", 1), Op("solve", 1, 3))
        self.assertEqual(parse_line("count", 1), Op("count", 1, 1, number=1000))
        self.assertEqual(parse_line("count 1", 1), Op("count", 1, 1, number=1))
        self.assertEqual(parse_line("count 10000", 1), Op("count", 1, 1, number=10000))
        self.assertEqual(parse_line("count 0050", 1), Op("count", 1, 1, number=50))

    def test_set_parse(self) -> None:
        self.assertEqual(
            parse_line("set 3 7 5", 1), Op("set", 1, 1, row=3, col=7, value=5)
        )
        self.assertEqual(
            parse_line("\tset\t 0 \t 8 9 ", 4), Op("set", 4, 2, row=0, col=8, value=9)
        )
        self.assertEqual(
            parse_line("set 08 00 09", 2), Op("set", 2, 1, row=8, col=0, value=9)
        )

    def test_unset_and_candidates_parse(self) -> None:
        self.assertEqual(parse_line("unset 0 8", 1), Op("unset", 1, 1, row=0, col=8))
        self.assertEqual(
            parse_line("candidates 4 4", 2), Op("candidates", 2, 1, row=4, col=4)
        )

    def test_puzzle_parse(self) -> None:
        op = parse_line(f"puzzle {EASY}", 5)
        self.assertEqual(op.kind, "puzzle")
        self.assertEqual(op.line, 5)
        self.assertEqual(op.column, 1)
        self.assertEqual(len(op.puzzle), 81)
        self.assertEqual(op.puzzle[0], 5)
        self.assertEqual(op.puzzle[2], 0)
        self.assertEqual(op.puzzle[4], 7)
        self.assertEqual(sum(1 for digit in op.puzzle if digit != 0), 30)

    def test_puzzle_dots_and_zeros_are_empty(self) -> None:
        op = parse_line(f"puzzle {DOT81}", 1)
        self.assertEqual(op.puzzle, [0] * 81)
        op = parse_line(f"puzzle {EMPTY81}", 1)
        self.assertEqual(op.puzzle, [0] * 81)
        mixed = "1" + "." * 80
        self.assertEqual(parse_line(f"puzzle {mixed}", 1).puzzle[0], 1)

    def test_puzzle_length_errors(self) -> None:
        for token in ("", "0" * 80, "0" * 82):
            if token == "":
                with self.assertRaises(ScriptError) as caught:
                    parse_line("puzzle", 2)
                self.assertEqual(caught.exception.column, 7)
                self.assertEqual(caught.exception.message, "puzzle requires an argument.")
                continue
            with self.assertRaises(ScriptError) as caught:
                parse_line(f"  puzzle {token}", 2)
            self.assertEqual(caught.exception.line, 2)
            self.assertEqual(caught.exception.column, 10)
            self.assertEqual(
                caught.exception.message,
                f"invalid puzzle: expected 81 characters, got {len(token)}.",
            )

    def test_puzzle_invalid_character_position(self) -> None:
        bad = list(EASY)
        bad[7] = "x"
        with self.assertRaises(ScriptError) as caught:
            parse_line("puzzle " + "".join(bad), 1)
        self.assertEqual(caught.exception.column, 8)
        self.assertEqual(
            caught.exception.message,
            "invalid puzzle: unexpected character 'x' at position 8.",
        )
        bad = list(EASY)
        bad[0] = "가"
        with self.assertRaises(ScriptError) as caught:
            parse_line("puzzle " + "".join(bad), 1)
        self.assertEqual(
            caught.exception.message,
            "invalid puzzle: unexpected character '가' at position 1.",
        )
        bad = list(EASY)
        bad[80] = "-"
        with self.assertRaises(ScriptError) as caught:
            parse_line("puzzle " + "".join(bad), 1)
        self.assertEqual(
            caught.exception.message,
            "invalid puzzle: unexpected character '-' at position 81.",
        )

    def test_puzzle_multibyte_token_is_81_code_points(self) -> None:
        # 80 ASCII digits plus one Hangul syllable = 81 code points (82 bytes).
        token = "0" * 80 + "가"
        with self.assertRaises(ScriptError) as caught:
            parse_line(f"puzzle {token}", 1)
        self.assertEqual(
            caught.exception.message,
            "invalid puzzle: unexpected character '가' at position 81.",
        )

    def test_extra_and_missing_arguments(self) -> None:
        cases = [
            ("set 1 2", 4, "set requires 3 arguments."),
            ("set 1", 4, "set requires 3 arguments."),
            ("set 1 2 3 4", 11, "unexpected argument '4'."),
            ("unset 1", 6, "unset requires 2 arguments."),
            ("unset 1 2 3", 11, "unexpected argument '3'."),
            ("candidates 1", 11, "candidates requires 2 arguments."),
            ("candidates 1 2 3", 16, "unexpected argument '3'."),
            ("count 5 6", 9, "unexpected argument '6'."),
            ("solve x", 7, "unexpected argument 'x'."),
            ("dump x", 6, "unexpected argument 'x'."),
            ("clear x", 7, "unexpected argument 'x'."),
        ]
        for text, column, message in cases:
            with self.subTest(text=text):
                with self.assertRaises(ScriptError) as caught:
                    parse_line(text, 1)
                self.assertEqual(caught.exception.column, column)
                self.assertEqual(caught.exception.message, message)

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  reset 1", 2)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.column, 3)
        self.assertEqual(caught.exception.message, "unknown command 'reset'.")

    def test_unknown_command_with_unicode(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("가나 1", 1)
        self.assertEqual(caught.exception.message, "unknown command '가나'.")

    def test_number_validation_row_column(self) -> None:
        cases = [
            ("set -1 0 5", 5, "invalid row '-1': expected a non-negative integer."),
            ("set 9 0 5", 5, "invalid row '9': exceeds 8."),
            ("set 100 0 5", 5, "invalid row '100': exceeds 8."),
            ("set 0 -1 5", 7, "invalid column '-1': expected a non-negative integer."),
            ("set 0 9 5", 7, "invalid column '9': exceeds 8."),
            ("set 0 0 0", 9, "invalid value '0': must be at least 1."),
            ("set 0 0 10", 9, "invalid value '10': exceeds 9."),
            ("set 0 0 x", 9, "invalid value 'x': expected a non-negative integer."),
            ("set 0 0 +5", 9, "invalid value '+5': expected a non-negative integer."),
            ("unset 9 0", 7, "invalid row '9': exceeds 8."),
            ("unset 0 9", 9, "invalid column '9': exceeds 8."),
            ("candidates 0 9", 14, "invalid column '9': exceeds 8."),
            ("count 0", 7, "invalid limit '0': must be at least 1."),
            ("count 10001", 7, "invalid limit '10001': exceeds 10000."),
            ("count -5", 7, "invalid limit '-5': expected a non-negative integer."),
        ]
        for text, column, message in cases:
            with self.subTest(text=text):
                with self.assertRaises(ScriptError) as caught:
                    parse_line(text, 1)
                self.assertEqual(caught.exception.column, column)
                self.assertEqual(caught.exception.message, message)

    def test_row_is_checked_before_column_and_value(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("set 9 9 99", 1)
        self.assertEqual(caught.exception.message, "invalid row '9': exceeds 8.")
        with self.assertRaises(ScriptError) as caught:
            parse_line("set 1 9 99", 1)
        self.assertEqual(caught.exception.message, "invalid column '9': exceeds 8.")

    def test_unicode_whitespace_is_not_a_separator(self) -> None:
        # A non-breaking space is not a blank, so it stays in the token.
        with self.assertRaises(ScriptError) as caught:
            parse_line("  puzzle\u00a0" + EASY, 1)
        self.assertEqual(caught.exception.column, 3)
        self.assertEqual(
            caught.exception.message, "unknown command 'puzzle\u00a0" + EASY + "'."
        )
        with self.assertRaises(ScriptError) as caught:
            parse_line("solve\u3000count", 1)
        self.assertEqual(caught.exception.message, "unknown command 'solve\u3000count'.")

    def test_unicode_character_inside_puzzle_token(self) -> None:
        bad = list(DOT81)
        bad[9] = "\u3000"
        with self.assertRaises(ScriptError) as caught:
            parse_line("puzzle " + "".join(bad), 1)
        self.assertEqual(caught.exception.column, 8)
        self.assertEqual(
            caught.exception.message,
            "invalid puzzle: unexpected character '\u3000' at position 10.",
        )

    def test_columns_with_multibyte_token(self) -> None:
        # `count` with a multi-byte invalid token reports the token column,
        # and the message keeps the token's code points intact.
        with self.assertRaises(ScriptError) as caught:
            parse_line("  count 5\uac00", 1)
        self.assertEqual(caught.exception.column, 9)
        self.assertEqual(
            caught.exception.message,
            "invalid limit '5\uac00': expected a non-negative integer.",
        )

    def test_parse_script_collects_ops_and_stops_on_first_error(self) -> None:
        source = Source("s.sd", ["# comment", "", "clear", "  count 7  ", "solve"])
        ops = parse_script(source)
        self.assertEqual(
            ops,
            [
                Op("clear", 3, 1),
                Op("count", 4, 3, number=7),
                Op("solve", 5, 1),
            ],
        )
        bad = Source("s.sd", ["solve", "clear", "set 0 0 5", "set 0 0 0"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(bad)
        self.assertEqual(caught.exception.line, 4)
        self.assertEqual(caught.exception.column, 9)
        self.assertEqual(caught.exception.message, "invalid value '0': must be at least 1.")


if __name__ == "__main__":
    unittest.main()
