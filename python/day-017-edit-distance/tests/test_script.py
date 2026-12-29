"""Tests for reading and parsing an operation script."""

from __future__ import annotations

import unittest

from editops.errors import InputError, ScriptError
from editops.script import (
    ARITY,
    MAX_COST,
    Source,
    decode_utf8,
    parse_cost,
    parse_line,
    parse_non_negative,
    parse_script,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"setA ab\n", "x"), "setA ab\n")

    def test_korean_and_emoji(self) -> None:
        text = "setA 안녕👋\nsetB \ue000x\n"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "x"), text)

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfsetA a\n", "x"), "setA a\n")

    def test_second_bom_is_kept(self) -> None:
        text = decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfsetA a\n", "x")
        self.assertEqual(text, "\ufeffsetA a\n")

    def test_bom_only(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf", "x"), "")

    def test_invalid_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"ok\n\xff", "s.edit")
        self.assertEqual(
            str(caught.exception), "'s.edit' is not valid UTF-8 (byte offset 3)."
        )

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
        self.assertEqual(decode_utf8(b"setA a\x00b\n", "x"), "setA a\x00b\n")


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


class ParseCostTests(unittest.TestCase):
    def test_zero_and_leading_zeros(self) -> None:
        self.assertEqual(parse_cost("0", 1, 1), 0)
        self.assertEqual(parse_cost("0007", 1, 1), 7)

    def test_maximum(self) -> None:
        self.assertEqual(parse_cost(str(MAX_COST), 1, 1), MAX_COST)

    def test_rejections(self) -> None:
        for token in ("-1", "+1", "1.5", "1e3", "abc", "3가"):
            with self.assertRaises(ScriptError) as caught:
                parse_cost(token, 2, 9)
            self.assertEqual(
                caught.exception.message,
                f"invalid cost '{token}': expected a non-negative integer.",
            )
            self.assertEqual((caught.exception.line, caught.exception.column), (2, 9))

    def test_exceeds(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_cost("1000000001", 3, 4)
        self.assertEqual(
            caught.exception.message,
            "invalid cost '1000000001': exceeds 1000000000.",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 4))

    def test_huge_digits(self) -> None:
        for token in ("99999999999999999999", "1" + "0" * 400):
            with self.assertRaises(ScriptError) as caught:
                parse_cost(token, 1, 1)
            self.assertIn("exceeds 1000000000.", caught.exception.message)

    def test_generic_non_negative(self) -> None:
        self.assertEqual(parse_non_negative("0042", "thing", 100, 1, 1), 42)
        with self.assertRaises(ScriptError):
            parse_non_negative("101", "thing", 100, 1, 1)
        with self.assertRaises(ScriptError):
            parse_non_negative("", "thing", 100, 1, 1)


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comments(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t  ", 1))
        self.assertIsNone(parse_line("# comment", 1))
        self.assertIsNone(parse_line("   \t# indented comment", 1))

    def test_hash_is_literal_inside_a_token(self) -> None:
        self.assertIsNone(parse_line("#setA x", 1))
        op = parse_line("setA #tag", 2)
        assert op is not None
        self.assertEqual(op.args, ["#tag"])
        with self.assertRaises(ScriptError) as caught:
            parse_line("setA #tag extra", 2)
        self.assertEqual(caught.exception.message, "unexpected argument 'extra'.")

    def test_set_a_with_token(self) -> None:
        op = parse_line("setA kitten", 3)
        assert op is not None
        self.assertEqual((op.kind, op.line, op.column, op.args), ("setA", 3, 1, ["kitten"]))

    def test_set_a_without_argument_is_empty(self) -> None:
        op = parse_line("  setA", 1)
        assert op is not None
        self.assertEqual((op.kind, op.column, op.args), ("setA", 3, []))
        op = parse_line("setA   \t", 1)
        assert op is not None
        self.assertEqual(op.args, [])

    def test_set_b_with_token(self) -> None:
        op = parse_line("setB 안녕👋", 1)
        assert op is not None
        self.assertEqual(op.args, ["안녕👋"])

    def test_set_a_extra_argument_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("setA 안녕 extra", 4)
        self.assertEqual(caught.exception.message, "unexpected argument 'extra'.")
        # s=1..4, space 5, 안 6, 녕 7, space 8, extra starts at 9.
        self.assertEqual((caught.exception.line, caught.exception.column), (4, 9))

    def test_clear_a_and_clear_b(self) -> None:
        for command in ("clearA", "clearB"):
            op = parse_line(command, 1)
            assert op is not None
            self.assertEqual((op.kind, op.column, op.args), (command, 1, []))

    def test_zero_argument_commands(self) -> None:
        for command in ("distance", "align", "ops", "table", "dump", "clear"):
            op = parse_line(f"  {command}", 2)
            assert op is not None
            self.assertEqual((op.kind, op.line, op.column), (command, 2, 3))

    def test_costs_parsed(self) -> None:
        op = parse_line("costs 2 3 4", 1)
        assert op is not None
        self.assertEqual((op.kind, op.ins, op.dele, op.sub), ("costs", 2, 3, 4))

    def test_costs_leading_zeros_and_max(self) -> None:
        op = parse_line("costs 000 0002 1000000000", 1)
        assert op is not None
        self.assertEqual((op.ins, op.dele, op.sub), (0, 2, 1000000000))

    def test_costs_invalid_first_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("costs x 1 1", 1)
        self.assertEqual(
            caught.exception.message, "invalid cost 'x': expected a non-negative integer."
        )
        self.assertEqual(caught.exception.column, 7)

    def test_costs_invalid_second_token_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("costs 1 -2 1", 1)
        self.assertEqual(
            caught.exception.message, "invalid cost '-2': expected a non-negative integer."
        )
        self.assertEqual(caught.exception.column, 9)

    def test_costs_exceeds_third_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("costs 1 2 1000000001", 1)
        self.assertEqual(
            caught.exception.message, "invalid cost '1000000001': exceeds 1000000000."
        )
        self.assertEqual(caught.exception.column, 11)

    def test_costs_missing_arguments(self) -> None:
        for text in ("costs", "costs 1", "costs 1 2", "costs   "):
            with self.assertRaises(ScriptError) as caught:
                parse_line(text, 5)
            self.assertEqual(caught.exception.message, "costs requires 3 arguments.")
            self.assertEqual((caught.exception.line, caught.exception.column), (5, 6))

    def test_costs_extra_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("costs 1 2 3 4", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '4'.")
        self.assertEqual(caught.exception.column, 13)

    def test_zero_argument_commands_reject_arguments(self) -> None:
        for command in ("distance", "align", "ops", "table", "dump", "clear", "clearA"):
            with self.assertRaises(ScriptError) as caught:
                parse_line(f"{command} now", 2)
            self.assertEqual(caught.exception.message, "unexpected argument 'now'.")
            self.assertEqual((caught.exception.line, caught.exception.column), (2, len(command) + 2))

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  frobnicate x", 3)
        self.assertEqual(caught.exception.message, "unknown command 'frobnicate'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 3))

    def test_unknown_command_unicode(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("설정 a", 1)
        self.assertEqual(caught.exception.message, "unknown command '설정'.")
        self.assertEqual(caught.exception.column, 1)

    def test_tabs_separate_tokens(self) -> None:
        op = parse_line("setA\t\tabc\t", 1)
        assert op is not None
        self.assertEqual(op.args, ["abc"])

    def test_tokens_may_hold_punctuation(self) -> None:
        for token in ('""', "a->b", "-", "a:b", "[]", "{x}", "a=b"):
            op = parse_line(f"setA {token}", 1)
            assert op is not None
            self.assertEqual(op.args, [token])

    def test_nul_inside_token(self) -> None:
        op = parse_line("setA a\x00b", 1)
        assert op is not None
        self.assertEqual(op.args, ["a\x00b"])

    def test_arity_table(self) -> None:
        self.assertEqual(ARITY["setA"], -1)
        self.assertEqual(ARITY["setB"], -1)
        self.assertEqual(ARITY["costs"], 3)
        self.assertEqual(ARITY["distance"], 0)
        self.assertEqual(ARITY["table"], 0)
        self.assertNotIn("set", ARITY)


class ParseScriptTests(unittest.TestCase):
    def test_skips_blank_and_comment_lines(self) -> None:
        source = Source("x", ["# c", "", "  ", "setA a", "\t# d", "distance"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["setA", "distance"])

    def test_stops_at_first_error(self) -> None:
        source = Source("x", ["setA a", "bogus", "distance"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")

    def test_syntax_error_after_valid_line_comes_first(self) -> None:
        source = Source("x", ["distance", "costs 1 2"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 6))

    def test_empty_source(self) -> None:
        self.assertEqual(parse_script(Source("x", [])), [])


if __name__ == "__main__":
    unittest.main()
