"""Tests for reading and parsing an operation script."""

from __future__ import annotations

import unittest

from dagops.errors import InputError, ScriptError
from dagops.script import (
    ARITY,
    MAX_WEIGHT,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    parse_weight,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"addVertex a\n", "x"), "addVertex a\n")

    def test_korean_and_emoji(self) -> None:
        text = "addVertex 안녕\naddEdge 안녕 👋 3\n"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "x"), text)

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfaddVertex a\n", "x"), "addVertex a\n")

    def test_second_bom_is_kept(self) -> None:
        text = decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfaddVertex a\n", "x")
        self.assertEqual(text, "\ufeffaddVertex a\n")

    def test_bom_only(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf", "x"), "")

    def test_invalid_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"ok\n\xff", "s.dag")
        self.assertEqual(str(caught.exception), "'s.dag' is not valid UTF-8 (byte offset 3).")

    def test_invalid_after_korean(self) -> None:
        # "가" is 3 bytes, then a truncated sequence at offset 3.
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
        self.assertEqual(decode_utf8(b"addVertex a\x00b\n", "x"), "addVertex a\x00b\n")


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


class ParseWeightTests(unittest.TestCase):
    def test_zero(self) -> None:
        self.assertEqual(parse_weight("0", 1, 1), 0)

    def test_leading_zeros(self) -> None:
        self.assertEqual(parse_weight("0007", 1, 1), 7)

    def test_maximum(self) -> None:
        self.assertEqual(parse_weight(str(MAX_WEIGHT), 1, 1), MAX_WEIGHT)

    def test_negative_and_sign_rejected(self) -> None:
        for token in ("-1", "+1"):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 2, 9)
            self.assertEqual(
                caught.exception.message,
                f"invalid weight '{token}': expected a non-negative integer.",
            )
            self.assertEqual((caught.exception.line, caught.exception.column), (2, 9))

    def test_decimal_and_text_rejected(self) -> None:
        for token in ("1.5", "1e3", "abc", "3가"):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 1, 1)
            self.assertEqual(
                caught.exception.message,
                f"invalid weight '{token}': expected a non-negative integer.",
            )

    def test_exceeds_maximum(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_weight("9223372036854775808", 3, 4)
        self.assertEqual(
            caught.exception.message,
            "invalid weight '9223372036854775808': exceeds 9223372036854775807.",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 4))

    def test_decimal_form_of_maximum_plus_one_and_beyond(self) -> None:
        for token in ("99999999999999999999", "1" + "0" * 400):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 1, 1)
            self.assertIn("exceeds 9223372036854775807.", caught.exception.message)


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t ", 1))
        self.assertIsNone(parse_line("  # comment", 1))
        self.assertIsNone(parse_line("#", 1))

    def test_arity_table(self) -> None:
        self.assertEqual(ARITY["addVertex"], 1)
        self.assertEqual(ARITY["addEdge"], 3)
        for command in (
            "vertices",
            "edges",
            "empty",
            "clear",
            "toposort",
            "schedule",
            "criticalPath",
            "dump",
        ):
            self.assertEqual(ARITY[command], 0)
        self.assertEqual(len(ARITY), 10)

    def test_add_vertex(self) -> None:
        op = parse_line("  addVertex  가 ", 4)
        assert op is not None
        self.assertEqual(op.kind, "addVertex")
        self.assertEqual(op.args, ["가"])
        self.assertEqual((op.line, op.column), (4, 3))

    def test_add_edge(self) -> None:
        op = parse_line("addEdge a b 42", 2)
        assert op is not None
        self.assertEqual(op.kind, "addEdge")
        self.assertEqual(op.args, ["a", "b"])
        self.assertEqual(op.weight, 42)

    def test_tokens_separated_by_tabs(self) -> None:
        op = parse_line("addEdge\tu\tv\t007", 1)
        assert op is not None
        self.assertEqual(op.args, ["u", "v"])
        self.assertEqual(op.weight, 7)

    def test_inline_hash_is_not_a_comment(self) -> None:
        op = parse_line("addVertex #tag", 1)
        assert op is not None
        self.assertEqual(op.args, ["#tag"])

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  union a b", 5)
        self.assertEqual(caught.exception.message, "unknown command 'union'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (5, 3))

    def test_missing_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("addVertex", 1)
        self.assertEqual(caught.exception.message, "addVertex requires an argument.")
        self.assertEqual(caught.exception.column, 10)

        with self.assertRaises(ScriptError) as caught:
            parse_line("  addEdge a 3", 2)
        self.assertEqual(caught.exception.message, "addEdge requires 3 arguments.")
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 10))

    def test_extra_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("toposort now", 7)
        self.assertEqual(caught.exception.message, "unexpected argument 'now'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (7, 10))

        with self.assertRaises(ScriptError) as caught:
            parse_line("addVertex a b", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'b'.")
        self.assertEqual(caught.exception.column, 13)

    def test_weight_error_column_uses_code_points(self) -> None:
        # "addEdge 한글 👋 -3": command 7 cp + space; "한글" 2 cp; space; "👋" 1 cp; space
        with self.assertRaises(ScriptError) as caught:
            parse_line("addEdge 한글 👋 -3", 1)
        self.assertEqual(caught.exception.message, "invalid weight '-3': expected a non-negative integer.")
        self.assertEqual(caught.exception.column, 14)

    def test_weight_validated_before_run(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("addEdge a b 9223372036854775808", 1)
        self.assertEqual(caught.exception.column, 13)
        self.assertIn("exceeds", caught.exception.message)


class ParseScriptTests(unittest.TestCase):
    def test_comments_and_blanks_skipped(self) -> None:
        source = Source("s", ["# c", "", "addVertex a", "   ", "  # d", "toposort"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["addVertex", "toposort"])
        self.assertEqual(ops[1].line, 6)

    def test_first_error_stops_parse(self) -> None:
        source = Source("s", ["addVertex a", "nope", "addVertex b"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 2)

    def test_parse_whole_script_before_running(self) -> None:
        # A runtime error on line 1 does not hide a syntax error on line 3.
        source = Source("s", ["addVertex a", "addVertex a", "bogus"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")
