"""Tests for reading and parsing an operation script."""

from __future__ import annotations

import unittest

from dsuops.errors import InputError, ScriptError
from dsuops.script import (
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
        self.assertEqual(decode_utf8(b"add a\n", "x"), "add a\n")

    def test_korean_and_emoji(self) -> None:
        text = "add 안녕\nunion 안녕 👋\n"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "x"), text)

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfadd a\n", "x"), "add a\n")

    def test_second_bom_is_kept(self) -> None:
        text = decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfadd a\n", "x")
        self.assertEqual(text, "\ufeffadd a\n")

    def test_bom_only(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf", "x"), "")

    def test_invalid_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"ok\n\xff", "s.dsu")
        self.assertEqual(str(caught.exception), "'s.dsu' is not valid UTF-8 (byte offset 3).")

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
        self.assertEqual(decode_utf8(b"add a\x00b\n", "x"), "add a\x00b\n")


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

    def test_lone_terminator(self) -> None:
        self.assertEqual(split_lines("\n"), [""])


class ParseWeightTests(unittest.TestCase):
    def test_accepts_zero_and_leading_zeros(self) -> None:
        self.assertEqual(parse_weight("0", 1, 1), 0)
        self.assertEqual(parse_weight("007", 1, 1), 7)

    def test_accepts_maximum(self) -> None:
        self.assertEqual(parse_weight(str(MAX_WEIGHT), 1, 1), MAX_WEIGHT)

    def test_rejects_negative_sign_and_decimal(self) -> None:
        for token in ("-1", "+1", "1.5", "1e3", "1_000", "0x10", "abc", "", "1 2"):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 2, 5)
            self.assertEqual(
                caught.exception.message,
                f"invalid weight '{token}': expected a non-negative integer.",
            )
            self.assertEqual((caught.exception.line, caught.exception.column), (2, 5))

    def test_rejects_over_maximum(self) -> None:
        for token in (str(MAX_WEIGHT + 1), "9" * 30):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 3, 4)
            self.assertEqual(
                caught.exception.message,
                f"invalid weight '{token}': exceeds {MAX_WEIGHT}.",
            )


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        for line in ("", "   ", "\t\t", "# comment", "   # comment", "\t#x"):
            self.assertIsNone(parse_line(line, 1))

    def test_every_command_arity(self) -> None:
        self.assertEqual(
            ARITY,
            {
                "add": 1,
                "union": 2,
                "find": 1,
                "same": 2,
                "size": 1,
                "components": 0,
                "edge": 3,
                "mst": 0,
                "dump": 0,
                "clear": 0,
            },
        )

    def test_simple_commands(self) -> None:
        op = parse_line("add a", 1)
        self.assertEqual((op.kind, op.args, op.line, op.column, op.weight), ("add", ["a"], 1, 1, 0))
        op = parse_line("union a b", 1)
        self.assertEqual(op.args, ["a", "b"])
        op = parse_line("same a b", 1)
        self.assertEqual(op.args, ["a", "b"])
        op = parse_line("find a", 1)
        self.assertEqual(op.args, ["a"])
        op = parse_line("size a", 1)
        self.assertEqual(op.args, ["a"])

    def test_no_argument_commands(self) -> None:
        for name in ("components", "mst", "dump", "clear"):
            op = parse_line(name, 4)
            self.assertEqual((op.kind, op.args, op.line, op.column), (name, [], 4, 1))

    def test_tabs_and_spaces_separate_tokens(self) -> None:
        op = parse_line("\t  union\t\ta \t b  ", 1)
        self.assertEqual((op.kind, op.args, op.column), ("union", ["a", "b"], 4))

    def test_edge_keeps_two_names_and_weight(self) -> None:
        op = parse_line("edge a b 42", 7)
        self.assertEqual((op.kind, op.args, op.weight, op.line, op.column), ("edge", ["a", "b"], 42, 7, 1))

    def test_edge_weight_zero_and_max(self) -> None:
        self.assertEqual(parse_line("edge a b 0", 1).weight, 0)
        self.assertEqual(parse_line(f"edge a b {MAX_WEIGHT}", 1).weight, MAX_WEIGHT)

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("connect a b", 2)
        self.assertEqual(caught.exception.message, "unknown command 'connect'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 1))

    def test_unknown_command_column_after_spaces(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("   bogus", 1)
        self.assertEqual((caught.exception.line, caught.exception.column), (1, 4))

    def test_unknown_unicode_command_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  합치기 a b", 1)
        self.assertEqual(caught.exception.message, "unknown command '합치기'.")
        self.assertEqual(caught.exception.column, 3)

    def test_missing_arguments(self) -> None:
        cases = [
            ("add", "add requires an argument."),
            ("find", "find requires an argument."),
            ("size", "size requires an argument."),
            ("union a", "union requires 2 arguments."),
            ("same", "same requires 2 arguments."),
            ("edge a b", "edge requires 3 arguments."),
        ]
        for line, message in cases:
            with self.assertRaises(ScriptError) as caught:
                parse_line("  " + line, 3)
            self.assertEqual(caught.exception.message, message)
            self.assertEqual(caught.exception.line, 3)
            self.assertEqual(caught.exception.column, 3 + len(line.split(" ")[0]))

    def test_unexpected_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("add a b", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'b'.")
        self.assertEqual(caught.exception.column, 7)

    def test_unexpected_argument_on_no_argument_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("mst extra", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'extra'.")
        self.assertEqual(caught.exception.column, 5)

    def test_extra_argument_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("add 👋 가 나", 1)
        # a(1)d(2)d(3) space(4) 👋(5) space(6) 가(7) space(8) 나(9)
        self.assertEqual(caught.exception.message, "unexpected argument '가'.")
        self.assertEqual(caught.exception.column, 7)

    def test_weight_error_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  edge 👋 가 -3", 1)
        # "  " (1-2) edge (3-6) space 7 👋 8 space 9 가 10 space 11 -3 12
        self.assertEqual(caught.exception.column, 12)
        self.assertEqual(caught.exception.message, "invalid weight '-3': expected a non-negative integer.")

    def test_hash_inside_token_is_kept(self) -> None:
        self.assertEqual(parse_line("add a#b", 1).args, ["a#b"])
        self.assertEqual(parse_line("add #a", 1).args, ["#a"])

    def test_nul_and_unicode_names_are_tokens(self) -> None:
        op = parse_line("union a\x00b 가👋", 1)
        self.assertEqual(op.args, ["a\x00b", "가👋"])

    def test_command_is_case_sensitive(self) -> None:
        with self.assertRaises(ScriptError):
            parse_line("ADD a", 1)


class ParseScriptTests(unittest.TestCase):
    def test_one_op_per_non_blank_line(self) -> None:
        source = Source("s", ["# header", "", "add a", "  add b  ", "union a b"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["add", "add", "union"])
        self.assertEqual([op.line for op in ops], [3, 4, 5])

    def test_first_error_stops_the_parse(self) -> None:
        source = Source("s", ["add a", "bogus", "add b", "edge a b x"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 1))

    def test_syntax_error_later_line_beats_earlier_semantics(self) -> None:
        # Parsing never touches the DSU, so a runtime failure on line 1 does
        # not surface while a syntax error on line 2 does.
        source = Source("s", ["find missing", "add a", "connect x"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.message, "unknown command 'connect'.")

    def test_empty_script(self) -> None:
        self.assertEqual(parse_script(Source("s", [])), [])

    def test_edges_carry_weights(self) -> None:
        ops = parse_script(Source("s", ["add a", "add b", "edge a b 7"]))
        self.assertEqual((ops[2].args, ops[2].weight), (["a", "b"], 7))


if __name__ == "__main__":
    unittest.main()
