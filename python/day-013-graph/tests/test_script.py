"""Tests for strict UTF-8 decoding, line splitting and script parsing."""

from __future__ import annotations

import unittest

from graphops.errors import InputError, ScriptError
from graphops.script import (
    MAX_WEIGHT,
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    parse_weight,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_ascii_passthrough(self) -> None:
        self.assertEqual(decode_utf8(b"addEdge a b 1\n", "a"), "addEdge a b 1\n")

    def test_leading_bom_is_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfvertices", "a"), "vertices")

    def test_only_one_bom_is_dropped(self) -> None:
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfvertices", "a"),
            "\ufeffvertices",
        )

    def test_bom_inside_text_is_kept(self) -> None:
        self.assertEqual(decode_utf8(b"a\xef\xbb\xbfb", "a"), "a\ufeffb")

    def test_invalid_utf8_reports_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"abc\xffdef", "script.graph")
        self.assertEqual(
            str(caught.exception),
            "'script.graph' is not valid UTF-8 (byte offset 3).",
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


class ParseWeightTests(unittest.TestCase):
    def test_zero_and_leading_zeros(self) -> None:
        self.assertEqual(parse_weight("0", 1, 1), 0)
        self.assertEqual(parse_weight("0007", 1, 1), 7)

    def test_large_values(self) -> None:
        self.assertEqual(parse_weight("9007199254740993", 1, 1), 9007199254740993)
        self.assertEqual(parse_weight(str(MAX_WEIGHT), 1, 1), MAX_WEIGHT)

    def test_negative_sign_rejected(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_weight("-1", 3, 9)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (3, 9, "invalid weight '-1': expected a non-negative integer."),
        )

    def test_plus_sign_rejected(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_weight("+5", 1, 1)
        self.assertEqual(
            caught.exception.message,
            "invalid weight '+5': expected a non-negative integer.",
        )

    def test_non_digits_rejected(self) -> None:
        for token in ("abc", "1.5", "1e3", "3x", "٣", "½"):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 1, 1)
            self.assertEqual(
                caught.exception.message,
                f"invalid weight '{token}': expected a non-negative integer.",
            )

    def test_overflow_rejected(self) -> None:
        for token in ("9223372036854775808", "99999999999999999999"):
            with self.assertRaises(ScriptError) as caught:
                parse_weight(token, 2, 4)
            self.assertEqual(
                (caught.exception.line, caught.exception.column, caught.exception.message),
                (2, 4, f"invalid weight '{token}': exceeds 9223372036854775807."),
            )

    def test_overflow_detected_early_on_long_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_weight("1" + "0" * 100, 1, 1)
        self.assertEqual(
            caught.exception.message,
            f"invalid weight '{'1' + '0' * 100}': exceeds 9223372036854775807.",
        )


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment_lines(self) -> None:
        for text in ("", "   ", "\t\t", "  # comment", "#", "\t# x"):
            self.assertIsNone(parse_line(text, 1))

    def test_inline_hash_is_part_of_token(self) -> None:
        op = parse_line("addVertex a#b", 1)
        assert op is not None
        self.assertEqual(op.args, ["a#b"])

    def test_one_argument_commands(self) -> None:
        for command in ("addVertex", "neighbors", "degree", "bfs", "dfs", "distances"):
            op = parse_line(f"{command} word", 2)
            self.assertEqual(op, Op(kind=command, line=2, column=1, args=["word"]))

    def test_two_argument_commands(self) -> None:
        for command in ("removeEdge", "hasEdge", "connected", "shortestPath"):
            op = parse_line(f"{command} left right", 3)
            self.assertEqual(
                op, Op(kind=command, line=3, column=1, args=["left", "right"])
            )

    def test_zero_argument_commands(self) -> None:
        for command in ("vertices", "edges", "empty", "clear", "components", "dump"):
            op = parse_line(command, 4)
            self.assertEqual(op, Op(kind=command, line=4, column=1, args=[]))

    def test_add_edge_parses_weight(self) -> None:
        op = parse_line("addEdge a b 42", 1)
        self.assertEqual(
            op, Op(kind="addEdge", line=1, column=1, args=["a", "b"], weight=42)
        )

    def test_add_edge_zero_weight(self) -> None:
        op = parse_line("addEdge a b 0", 1)
        assert op is not None
        self.assertEqual(op.weight, 0)

    def test_add_edge_max_weight(self) -> None:
        op = parse_line(f"addEdge a b {MAX_WEIGHT}", 1)
        assert op is not None
        self.assertEqual(op.weight, MAX_WEIGHT)

    def test_tabs_and_spaces_separate_tokens(self) -> None:
        op = parse_line(" \t addEdge \t 안녕 \t b \t 3 ", 4)
        assert op is not None
        self.assertEqual((op.kind, op.args, op.weight, op.line), ("addEdge", ["안녕", "b"], 3, 4))

    def test_command_column_with_leading_blanks(self) -> None:
        op = parse_line("\t  bfs a", 1)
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

    def test_missing_one_argument_reports_column_after_command(self) -> None:
        for command in ("addVertex", "neighbors", "degree", "bfs", "dfs", "distances"):
            with self.assertRaises(ScriptError) as caught:
                parse_line(f"  {command}", 2)
            self.assertEqual(
                (caught.exception.line, caught.exception.column, caught.exception.message),
                (2, 3 + len(command), f"{command} requires an argument."),
            )

    def test_missing_two_arguments(self) -> None:
        for command in ("removeEdge", "hasEdge", "connected", "shortestPath"):
            for line in (f"{command}", f"{command} a"):
                with self.assertRaises(ScriptError) as caught:
                    parse_line(line, 1)
                self.assertEqual(
                    (caught.exception.column, caught.exception.message),
                    (len(command) + 1, f"{command} requires 2 arguments."),
                )

    def test_missing_three_arguments(self) -> None:
        for line in ("addEdge", "addEdge a", "addEdge a b"):
            with self.assertRaises(ScriptError) as caught:
                parse_line(line, 1)
            self.assertEqual(
                (caught.exception.column, caught.exception.message),
                (8, "addEdge requires 3 arguments."),
            )

    def test_extra_argument_points_at_extra_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("connected cat dog bird", 7)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (7, 19, "unexpected argument 'bird'."),
        )

    def test_extra_argument_on_add_edge_is_reported_before_weight_check(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("addEdge a b nope c", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (18, "unexpected argument 'c'."),
        )

    def test_extra_argument_column_with_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("vertices 안녕", 1)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (1, 10, "unexpected argument '안녕'."),
        )

    def test_zero_argument_command_rejects_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("empty true", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'true'.")

    def test_invalid_weight_points_at_weight_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("addEdge a b -1", 1)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (1, 13, "invalid weight '-1': expected a non-negative integer."),
        )

    def test_invalid_weight_column_counts_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("addEdge 안녕 b abc", 2)
        # addEdge(1-7) space(8) 안녕(9-10) space(11) b(12) space(13) abc(14)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 14, "invalid weight 'abc': expected a non-negative integer."),
        )

    def test_weight_overflow_points_at_weight_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  addEdge a b 9223372036854775808", 1)
        self.assertEqual(
            (caught.exception.column, caught.exception.message),
            (15, "invalid weight '9223372036854775808': exceeds 9223372036854775807."),
        )

    def test_other_commands_do_not_validate_their_arguments_as_weights(self) -> None:
        op = parse_line("addVertex -1", 1)
        assert op is not None
        self.assertEqual(op.args, ["-1"])


class ParseScriptTests(unittest.TestCase):
    def test_parses_all_lines_in_order(self) -> None:
        source = Source(
            "s",
            [
                "# comment",
                "",
                "addEdge a b 1",
                "  addVertex c",
                "bfs a",
                "\tdump",
            ],
        )
        ops = parse_script(source)
        self.assertEqual(
            [op.kind for op in ops], ["addEdge", "addVertex", "bfs", "dump"]
        )
        self.assertEqual([op.line for op in ops], [3, 4, 5, 6])

    def test_first_error_stops_parse(self) -> None:
        source = Source("s", ["addVertex a", "bogus", "addVertex b", "oops"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(
            (caught.exception.line, caught.exception.message),
            (2, "unknown command 'bogus'."),
        )

    def test_weight_syntax_error_beats_later_runtime_error(self) -> None:
        source = Source("s", ["removeEdge x y", "addEdge a b -5"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(
            (caught.exception.line, caught.exception.message),
            (2, "invalid weight '-5': expected a non-negative integer."),
        )

    def test_empty_script(self) -> None:
        self.assertEqual(parse_script(Source("s", [])), [])


if __name__ == "__main__":
    unittest.main()
