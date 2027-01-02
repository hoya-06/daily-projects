"""Tests for strict UTF-8 decoding, line splitting and script parsing."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from intervalops.errors import InputError, ScriptError
from intervalops.script import (
    DEFAULT_WEIGHT,
    MAX_VALUE,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)


def script_error(text: str, line: int = 1):
    with unittest.TestCase().assertRaises(ScriptError) as caught:
        parse_line(text, line)
    return caught.exception


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"dump\n", "x"), "dump\n")

    def test_korean_and_emoji(self) -> None:
        self.assertEqual(decode_utf8("한글👍\n".encode("utf-8"), "x"), "한글👍\n")

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfdump\n", "x"), "dump\n")

    def test_only_one_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfdump", "x"), "\ufeffdump")

    def test_bom_not_at_start_kept(self) -> None:
        self.assertEqual(decode_utf8(b"dump\xef\xbb\xbf", "x"), "dump\ufeff")

    def test_invalid_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"dump\n\xff", "s.iv")
        self.assertEqual(
            str(caught.exception),
            "'s.iv' is not valid UTF-8 (byte offset 5).",
        )

    def test_truncated_sequence_offset_counts_bytes(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8("가".encode("utf-8") + b"\xea\xb0", "f")
        self.assertEqual(str(caught.exception), "'f' is not valid UTF-8 (byte offset 3).")

    def test_surrogate_rejected(self) -> None:
        with self.assertRaises(InputError):
            decode_utf8(b"\xed\xa0\x80", "f")


class SplitLinesTests(unittest.TestCase):
    def test_empty(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_lf_crlf_bare_cr(self) -> None:
        self.assertEqual(split_lines("a\nb\r\nc\rd"), ["a", "b", "c", "d"])

    def test_trailing_terminator_no_extra_line(self) -> None:
        self.assertEqual(split_lines("a\n"), ["a"])
        self.assertEqual(split_lines("a\r\n"), ["a"])
        self.assertEqual(split_lines("a\r"), ["a"])

    def test_blank_lines_kept(self) -> None:
        self.assertEqual(split_lines("\n\na\n\n"), ["", "", "a", ""])

    def test_cr_lf_pair_split_once(self) -> None:
        self.assertEqual(split_lines("a\r\n\nb"), ["a", "", "b"])

    def test_mixed(self) -> None:
        self.assertEqual(split_lines("x\r\ny\rz\nw"), ["x", "y", "z", "w"])


class ReadScriptTests(unittest.TestCase):
    def test_stdin(self) -> None:
        source = read_script("-", io.BytesIO(b"clear\nschedule\n"))
        self.assertEqual(source.name, "<stdin>")
        self.assertEqual(source.lines, ["clear", "schedule"])

    def test_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "s.iv")
            with open(path, "wb") as handle:
                handle.write(b"\xef\xbb\xbfadd a 0 1\r\nschedule\r")
            source = read_script(path)
            self.assertEqual(source.name, path)
            self.assertEqual(source.lines, ["add a 0 1", "schedule"])

    def test_missing_file(self) -> None:
        with self.assertRaises(InputError) as caught:
            read_script("/definitely/not/here.iv")
        self.assertTrue(str(caught.exception).startswith("cannot read '/definitely/not/here.iv': "))

    def test_directory(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises(InputError) as caught:
                read_script(directory)
            self.assertTrue(str(caught.exception).startswith(f"cannot read '{directory}': "))


class ParseLineTests(unittest.TestCase):
    def test_blank_and_comment(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t  ", 1))
        self.assertIsNone(parse_line("# comment", 1))
        self.assertIsNone(parse_line("  \t# indented", 1))
        self.assertIsNone(parse_line("#", 1))

    def test_hash_inside_token_is_not_comment(self) -> None:
        op = parse_line("add a#b 1 2", 1)
        self.assertEqual(op.args, ["a#b"])

    def test_unknown_command(self) -> None:
        error = script_error("frobnicate")
        self.assertEqual((error.line, error.column, error.message), (1, 1, "unknown command 'frobnicate'."))

    def test_unknown_command_column_with_leading_blanks(self) -> None:
        error = script_error("  solve #tag")
        self.assertEqual(error.column, 3)
        self.assertEqual(error.message, "unknown command 'solve'.")

    def test_add_default_weight(self) -> None:
        op = parse_line("add a 1 4", 3)
        self.assertEqual(op.kind, "add")
        self.assertEqual(op.line, 3)
        self.assertEqual(op.column, 1)
        self.assertEqual(op.args, ["a"])
        self.assertEqual((op.start, op.end, op.weight), (1, 4, DEFAULT_WEIGHT))

    def test_add_with_weight(self) -> None:
        op = parse_line("  \tadd  alpha\t2   9\t0 ", 2)
        self.assertEqual((op.start, op.end, op.weight), (2, 9, 0))
        self.assertEqual(op.args, ["alpha"])
        self.assertEqual(op.column, 4)

    def test_add_leading_zeros(self) -> None:
        op = parse_line("add a 007 0010 0003", 1)
        self.assertEqual((op.start, op.end, op.weight), (7, 10, 3))

    def test_add_max_values(self) -> None:
        op = parse_line("add a 0 9223372036854775807 9223372036854775807", 1)
        self.assertEqual(op.start, 0)
        self.assertEqual(op.end, MAX_VALUE)
        self.assertEqual(op.weight, MAX_VALUE)

    def test_add_missing_arguments(self) -> None:
        for text, message in [
            ("add", "add requires 3 arguments."),
            ("add a", "add requires 3 arguments."),
            ("add a 1", "add requires 3 arguments."),
        ]:
            error = script_error(text)
            self.assertEqual(error.message, message)
            self.assertEqual(error.column, 4)

    def test_add_too_many_arguments(self) -> None:
        error = script_error("add a 1 2 3 4")
        self.assertEqual(error.message, "unexpected argument '4'.")
        self.assertEqual(error.column, 13)

    def test_remove_arguments(self) -> None:
        self.assertEqual(script_error("remove").message, "remove requires an argument.")
        self.assertEqual(script_error("remove").column, 7)
        error = script_error("remove a b")
        self.assertEqual(error.message, "unexpected argument 'b'.")
        self.assertEqual(error.column, 10)

    def test_zero_argument_commands(self) -> None:
        for command in ["schedule", "weighted", "merge", "dump", "clear"]:
            op = parse_line(command, 1)
            self.assertEqual(op.kind, command)
            error = script_error(f"{command} x")
            self.assertEqual(error.message, "unexpected argument 'x'.")
            self.assertEqual(error.column, len(command) + 2)

    def test_invalid_start_not_integer(self) -> None:
        error = script_error("add a -1 4")
        self.assertEqual(error.message, "invalid start '-1': expected a non-negative integer.")
        self.assertEqual(error.column, 7)

    def test_invalid_start_plus(self) -> None:
        error = script_error("add a +1 4")
        self.assertEqual(error.message, "invalid start '+1': expected a non-negative integer.")

    def test_invalid_end_decimal(self) -> None:
        error = script_error("add a 1 4.0")
        self.assertEqual(error.message, "invalid end '4.0': expected a non-negative integer.")
        self.assertEqual(error.column, 9)

    def test_invalid_weight_empty_like(self) -> None:
        error = script_error("add a 1 4 abc")
        self.assertEqual(error.message, "invalid weight 'abc': expected a non-negative integer.")
        self.assertEqual(error.column, 11)

    def test_start_exceeds(self) -> None:
        error = script_error("add a 9223372036854775808 9223372036854775809")
        self.assertEqual(
            error.message,
            "invalid start '9223372036854775808': exceeds 9223372036854775807.",
        )
        self.assertEqual(error.column, 7)

    def test_end_exceeds(self) -> None:
        error = script_error("add a 1 99999999999999999999999")
        self.assertEqual(
            error.message,
            "invalid end '99999999999999999999999': exceeds 9223372036854775807.",
        )

    def test_weight_exceeds(self) -> None:
        error = script_error("add a 1 4 9223372036854775808")
        self.assertEqual(
            error.message,
            "invalid weight '9223372036854775808': exceeds 9223372036854775807.",
        )

    def test_start_equals_end(self) -> None:
        error = script_error("add a 5 5")
        self.assertEqual(error.message, "invalid interval: start 5 must be less than end 5.")
        self.assertEqual(error.column, 9)

    def test_start_greater_than_end(self) -> None:
        error = script_error("add a 05 003")
        self.assertEqual(error.message, "invalid interval: start 5 must be less than end 3.")
        self.assertEqual(error.column, 10)

    def test_relation_error_after_weight_parse(self) -> None:
        # START/END/WEIGHT are parsed left to right, then START < END is checked.
        error = script_error("add a 5 3 bad")
        self.assertEqual(error.message, "invalid weight 'bad': expected a non-negative integer.")

    def test_columns_count_code_points(self) -> None:
        error = script_error("add 한글이름 1 2 3 4")
        self.assertEqual(error.message, "unexpected argument '4'.")
        # "add " (4) + "한글이름" (4) + " 1 2 3 " (7) = 15 -> column 16
        self.assertEqual(error.column, 16)

    def test_columns_with_emoji(self) -> None:
        error = script_error("add 👍 1 x")
        self.assertEqual(error.message, "invalid end 'x': expected a non-negative integer.")
        # "add " 4 + "👍" 1 + " 1 " 3 = 8 -> column 9
        self.assertEqual(error.column, 9)

    def test_tab_columns_count_as_one_code_point(self) -> None:
        error = script_error("\tadd\ta\tx\t4")
        self.assertEqual(error.column, 8)

    def test_name_may_contain_nul_and_hash(self) -> None:
        op = parse_line("add a\x00#b 1 2", 1)
        self.assertEqual(op.args, ["a\x00#b"])

    def test_remove_parses_name(self) -> None:
        op = parse_line("remove job-1", 1)
        self.assertEqual((op.kind, op.args), ("remove", ["job-1"]))

    def test_error_line_number_is_passed_through(self) -> None:
        error = script_error("bogus", line=17)
        self.assertEqual(error.line, 17)


class ParseScriptTests(unittest.TestCase):
    def test_parses_all_lines(self) -> None:
        source = Source(
            "x",
            [
                "# comment",
                "add a 1 3",
                "",
                "add b 3 5 2",
                "schedule",
                "weighted",
                "merge",
                "remove a",
                "dump",
                "clear",
            ],
        )
        ops = parse_script(source)
        self.assertEqual(
            [op.kind for op in ops],
            ["add", "add", "schedule", "weighted", "merge", "remove", "dump", "clear"],
        )
        self.assertEqual(ops[1].weight, 2)

    def test_first_error_stops_parse(self) -> None:
        source = Source("x", ["add a 1 2", "schedule extra", "bogus"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.message, "unexpected argument 'extra'.")

    def test_empty_script(self) -> None:
        self.assertEqual(parse_script(Source("x", [])), [])


if __name__ == "__main__":
    unittest.main()
