"""Tests for reading and parsing an operation script."""

from __future__ import annotations

import unittest

from knapops.errors import InputError, ScriptError
from knapops.script import (
    ARITY,
    MAX_CAPACITY,
    MAX_WEIGHT,
    Source,
    decode_utf8,
    parse_capacity,
    parse_line,
    parse_script,
    parse_value,
    parse_weight,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"add a 1 2\n", "x"), "add a 1 2\n")

    def test_korean_and_emoji(self) -> None:
        text = "add 안녕 1 2\nadd 👋 3 4\n"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "x"), text)

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfadd a 1 2\n", "x"), "add a 1 2\n")

    def test_second_bom_is_kept(self) -> None:
        text = decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfadd a 1 2\n", "x")
        self.assertEqual(text, "\ufeffadd a 1 2\n")

    def test_bom_only(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf", "x"), "")

    def test_invalid_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"ok\n\xff", "s.knap")
        self.assertEqual(str(caught.exception), "'s.knap' is not valid UTF-8 (byte offset 3).")

    def test_invalid_after_korean(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8("가".encode("utf-8") + b"\xea\xb0", "<stdin>")
        self.assertEqual(
            str(caught.exception), "'<stdin>' is not valid UTF-8 (byte offset 3)."
        )

    def test_overlong_and_surrogate_rejected(self) -> None:
        for data in (b"\xc0\x80", b"\xed\xa0\x80", b"\xf4\x90\x80\x80"):
            with self.assertRaises(InputError):
                decode_utf8(data, "x")

    def test_nul_byte_is_valid_utf8(self) -> None:
        self.assertEqual(decode_utf8(b"add a\x00b 1 2\n", "x"), "add a\x00b 1 2\n")


class SplitLinesTests(unittest.TestCase):
    def test_empty_text(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_lf_lines(self) -> None:
        self.assertEqual(split_lines("a\nb\n"), ["a", "b"])

    def test_no_trailing_newline(self) -> None:
        self.assertEqual(split_lines("a\nb"), ["a", "b"])

    def test_crlf(self) -> None:
        self.assertEqual(split_lines("a\r\nb\r\n"), ["a", "b"])

    def test_bare_cr(self) -> None:
        self.assertEqual(split_lines("a\rb\r"), ["a", "b"])

    def test_mixed_terminators(self) -> None:
        self.assertEqual(split_lines("a\r\nb\rc\nd"), ["a", "b", "c", "d"])

    def test_blank_lines_are_kept(self) -> None:
        self.assertEqual(split_lines("a\n\n\r\nb\n"), ["a", "", "", "b"])


class ParseNumberTests(unittest.TestCase):
    def test_weight_zero_and_leading_zeros(self) -> None:
        self.assertEqual(parse_weight("0", 1, 1), 0)
        self.assertEqual(parse_weight("0007", 1, 1), 7)

    def test_weight_maximum(self) -> None:
        self.assertEqual(parse_weight(str(MAX_WEIGHT), 1, 1), MAX_WEIGHT)

    def test_weight_rejections(self) -> None:
        for token in ("-1", "+1", "1.5", "1e3", "abc", "3가"):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 2, 9)
            self.assertEqual(
                caught.exception.message,
                f"invalid weight '{token}': expected a non-negative integer.",
            )
            self.assertEqual((caught.exception.line, caught.exception.column), (2, 9))

    def test_weight_exceeds(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_weight("9223372036854775808", 3, 4)
        self.assertEqual(
            caught.exception.message,
            "invalid weight '9223372036854775808': exceeds 9223372036854775807.",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 4))

    def test_weight_huge_digits(self) -> None:
        for token in ("99999999999999999999", "1" + "0" * 400):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 1, 1)
            self.assertIn("exceeds 9223372036854775807.", caught.exception.message)

    def test_value_parsing(self) -> None:
        self.assertEqual(parse_value("0", 1, 1), 0)
        self.assertEqual(parse_value(str(MAX_WEIGHT), 1, 1), MAX_WEIGHT)
        with self.assertRaises(ScriptError) as caught:
            parse_value("-4", 5, 7)
        self.assertEqual(
            caught.exception.message,
            "invalid value '-4': expected a non-negative integer.",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (5, 7))
        with self.assertRaises(ScriptError) as caught:
            parse_value("9223372036854775808", 5, 7)
        self.assertEqual(
            caught.exception.message,
            "invalid value '9223372036854775808': exceeds 9223372036854775807.",
        )

    def test_capacity_parsing(self) -> None:
        self.assertEqual(parse_capacity("0", 1, 1), 0)
        self.assertEqual(parse_capacity("0099", 1, 1), 99)
        self.assertEqual(parse_capacity(str(MAX_CAPACITY), 1, 1), MAX_CAPACITY)
        with self.assertRaises(ScriptError) as caught:
            parse_capacity("1000001", 4, 2)
        self.assertEqual(
            caught.exception.message,
            "invalid capacity '1000001': exceeds 1000000.",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (4, 2))
        with self.assertRaises(ScriptError) as caught:
            parse_capacity("10x", 4, 2)
        self.assertEqual(
            caught.exception.message,
            "invalid capacity '10x': expected a non-negative integer.",
        )


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t ", 1))
        self.assertIsNone(parse_line("  # comment", 1))
        self.assertIsNone(parse_line("#", 1))

    def test_arity_table(self) -> None:
        self.assertEqual(ARITY["add"], 3)
        self.assertEqual(ARITY["remove"], 1)
        self.assertEqual(ARITY["solve"], 1)
        self.assertEqual(ARITY["table"], 1)
        for command in ("items", "size", "empty", "dump", "clear"):
            self.assertEqual(ARITY[command], 0)
        self.assertEqual(len(ARITY), 9)

    def test_add_item(self) -> None:
        op = parse_line("  add  가  2 3 ", 4)
        assert op is not None
        self.assertEqual(op.kind, "add")
        self.assertEqual(op.args, ["가"])
        self.assertEqual((op.weight, op.value), (2, 3))
        self.assertEqual((op.line, op.column), (4, 3))

    def test_add_item_tabs(self) -> None:
        op = parse_line("add\tapple\t007\t0009", 1)
        assert op is not None
        self.assertEqual(op.args, ["apple"])
        self.assertEqual((op.weight, op.value), (7, 9))

    def test_remove_solve_table(self) -> None:
        op = parse_line("remove apple", 2)
        assert op is not None
        self.assertEqual((op.kind, op.args), ("remove", ["apple"]))
        op = parse_line("solve 0025", 3)
        assert op is not None
        self.assertEqual((op.kind, op.capacity), ("solve", 25))
        op = parse_line("table 7", 4)
        assert op is not None
        self.assertEqual((op.kind, op.capacity), ("table", 7))

    def test_inline_hash_is_not_a_comment(self) -> None:
        op = parse_line("add #tag 1 2", 1)
        assert op is not None
        self.assertEqual(op.args, ["#tag"])

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  solve2 3", 5)
        self.assertEqual(caught.exception.message, "unknown command 'solve2'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (5, 3))

    def test_missing_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("remove", 1)
        self.assertEqual(caught.exception.message, "remove requires an argument.")
        self.assertEqual(caught.exception.column, 7)

        with self.assertRaises(ScriptError) as caught:
            parse_line("  add a 1", 2)
        self.assertEqual(caught.exception.message, "add requires 3 arguments.")
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 6))

        with self.assertRaises(ScriptError) as caught:
            parse_line("solve", 3)
        self.assertEqual(caught.exception.message, "solve requires an argument.")
        self.assertEqual(caught.exception.column, 6)

    def test_extra_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("size now", 7)
        self.assertEqual(caught.exception.message, "unexpected argument 'now'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (7, 6))

        with self.assertRaises(ScriptError) as caught:
            parse_line("add a 1 2 3", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '3'.")
        self.assertEqual(caught.exception.column, 11)

        with self.assertRaises(ScriptError) as caught:
            parse_line("solve 5 6", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '6'.")
        self.assertEqual(caught.exception.column, 9)

    def test_weight_and_value_error_columns_use_code_points(self) -> None:
        # "add 한글 -3 5": command 3 cp + space; "한글" 2 cp; space; "-3" at col 8
        with self.assertRaises(ScriptError) as caught:
            parse_line("add 한글 -3 5", 1)
        self.assertEqual(
            caught.exception.message,
            "invalid weight '-3': expected a non-negative integer.",
        )
        self.assertEqual(caught.exception.column, 8)

        # "add 한글 2 -5": "add"=3, space, "한글"=2, space, "2"=1, space → col 10
        with self.assertRaises(ScriptError) as caught:
            parse_line("add 한글 2 -5", 1)
        self.assertEqual(
            caught.exception.message,
            "invalid value '-5': expected a non-negative integer.",
        )
        self.assertEqual(caught.exception.column, 10)

        # "solve 한글": capacity token at column 7 in code points
        with self.assertRaises(ScriptError) as caught:
            parse_line("solve 한글", 1)
        self.assertEqual(
            caught.exception.message,
            "invalid capacity '한글': expected a non-negative integer.",
        )
        self.assertEqual(caught.exception.column, 7)

    def test_large_numbers_validated_before_run(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("add a 9223372036854775808 1", 1)
        self.assertEqual(caught.exception.column, 7)
        self.assertIn("exceeds", caught.exception.message)
        with self.assertRaises(ScriptError) as caught:
            parse_line("add a 1 9223372036854775808", 1)
        self.assertEqual(caught.exception.column, 9)
        with self.assertRaises(ScriptError) as caught:
            parse_line("solve 1000001", 1)
        self.assertEqual(caught.exception.column, 7)


class ParseScriptTests(unittest.TestCase):
    def test_comments_and_blanks_skipped(self) -> None:
        source = Source("s", ["# c", "", "add a 1 2", "   ", "  # d", "size"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["add", "size"])
        self.assertEqual(ops[1].line, 6)

    def test_first_error_stops_parse(self) -> None:
        source = Source("s", ["add a 1 2", "nope", "add b 1 2"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 2)

    def test_parse_whole_script_before_running(self) -> None:
        source = Source("s", ["add a 1 2", "add a 1 2", "bogus"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")
        self.assertEqual(caught.exception.line, 3)


if __name__ == "__main__":
    unittest.main()
