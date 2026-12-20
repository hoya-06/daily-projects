"""Tests for reading, decoding, splitting and parsing operation scripts."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from dequeops.errors import InputError, ScriptError
from dequeops.script import (
    MAX_INDEX,
    Source,
    decode_utf8,
    parse_index,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"push_back a\n", "s.dq"), "push_back a\n")

    def test_korean_decodes(self) -> None:
        self.assertEqual(decode_utf8("안녕\n".encode("utf-8"), "s.dq"), "안녕\n")

    def test_one_leading_bom_is_dropped(self) -> None:
        data = b"\xef\xbb\xbf" + b"push_back a\n"
        self.assertEqual(decode_utf8(data, "s.dq"), "push_back a\n")

    def test_only_one_bom_is_dropped(self) -> None:
        data = b"\xef\xbb\xbf\xef\xbb\xbfx"
        self.assertEqual(decode_utf8(data, "s.dq"), "\ufeffx")

    def test_invalid_byte_reports_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"abc\xffdef", "s.dq")
        self.assertEqual(
            str(caught.exception), "'s.dq' is not valid UTF-8 (byte offset 3)."
        )

    def test_truncated_sequence_reports_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8("가".encode("utf-8")[:2], "s.dq")
        self.assertEqual(
            str(caught.exception), "'s.dq' is not valid UTF-8 (byte offset 0)."
        )

    def test_offset_counts_bytes_not_characters(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8("가".encode("utf-8") + b"\xc0", "s.dq")
        self.assertEqual(
            str(caught.exception), "'s.dq' is not valid UTF-8 (byte offset 3)."
        )


class SplitTests(unittest.TestCase):
    def test_empty_text_has_no_lines(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_single_line_without_terminator(self) -> None:
        self.assertEqual(split_lines("dump"), ["dump"])

    def test_lf_lines(self) -> None:
        self.assertEqual(split_lines("a\nb\n"), ["a", "b"])

    def test_crlf_lines(self) -> None:
        self.assertEqual(split_lines("a\r\nb\r\n"), ["a", "b"])

    def test_bare_cr_lines(self) -> None:
        self.assertEqual(split_lines("a\rb\r"), ["a", "b"])

    def test_mixed_terminators(self) -> None:
        self.assertEqual(split_lines("a\nb\r\nc\rd"), ["a", "b", "c", "d"])

    def test_blank_lines_are_kept(self) -> None:
        self.assertEqual(split_lines("a\n\nb\n"), ["a", "", "b"])

    def test_trailing_terminator_adds_no_line(self) -> None:
        self.assertEqual(split_lines("a\n"), ["a"])

    def test_two_trailing_terminators_add_one_empty_line(self) -> None:
        self.assertEqual(split_lines("a\n\n"), ["a", ""])


class ParseIndexTests(unittest.TestCase):
    def test_zero(self) -> None:
        self.assertEqual(parse_index("0", 1, 1), 0)

    def test_large_allowed(self) -> None:
        self.assertEqual(parse_index("1000000", 1, 1), MAX_INDEX)

    def test_above_maximum_rejected(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_index("1000001", 2, 5)
        self.assertEqual(
            caught.exception.message,
            "invalid index '1000001': expected a non-negative integer.",
        )
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 5))

    def test_negative_rejected(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_index("-1", 1, 5)
        self.assertEqual(
            caught.exception.message,
            "invalid index '-1': expected a non-negative integer.",
        )

    def test_letters_rejected(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_index("1a", 1, 5)
        self.assertEqual(
            caught.exception.message,
            "invalid index '1a': expected a non-negative integer.",
        )

    def test_plus_sign_rejected(self) -> None:
        with self.assertRaises(ScriptError):
            parse_index("+1", 1, 5)

    def test_empty_rejected(self) -> None:
        with self.assertRaises(ScriptError):
            parse_index("", 1, 5)

    def test_fullwidth_digit_rejected(self) -> None:
        with self.assertRaises(ScriptError):
            parse_index("１", 1, 5)


class ParseLineTests(unittest.TestCase):
    def test_blank_line_is_none(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("   \t  ", 1))

    def test_comment_line_is_none(self) -> None:
        self.assertIsNone(parse_line("# push_back a", 1))
        self.assertIsNone(parse_line("   \t# comment", 1))

    def test_push_back_parses_value(self) -> None:
        op = parse_line("push_back hello", 3)
        self.assertEqual(op.kind, "push_back")
        self.assertEqual(op.value, "hello")
        self.assertEqual((op.line, op.column), (3, 1))

    def test_push_front_parses_value(self) -> None:
        op = parse_line("push_front 안녕", 1)
        self.assertEqual(op.kind, "push_front")
        self.assertEqual(op.value, "안녕")

    def test_value_can_contain_hash(self) -> None:
        op = parse_line("push_back #tag", 1)
        self.assertEqual(op.value, "#tag")

    def test_value_can_contain_comma(self) -> None:
        op = parse_line("push_back a,b", 1)
        self.assertEqual(op.value, "a,b")

    def test_indented_command_column(self) -> None:
        op = parse_line("\t  push_back a", 1)
        self.assertEqual(op.column, 4)

    def test_trailing_spaces_ignored(self) -> None:
        op = parse_line("push_back a   \t", 1)
        self.assertEqual(op.value, "a")

    def test_all_zero_argument_commands(self) -> None:
        for command in [
            "pop_front",
            "pop_back",
            "peek_front",
            "peek_back",
            "size",
            "empty",
            "clear",
            "dump",
        ]:
            op = parse_line(command, 1)
            self.assertEqual(op.kind, command)
            self.assertEqual(op.column, 1)

    def test_get_parses_index(self) -> None:
        op = parse_line("get 12", 1)
        self.assertEqual(op.kind, "get")
        self.assertEqual(op.index, 12)
        self.assertIsNone(op.value)

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  push a", 4)
        self.assertEqual(caught.exception.message, "unknown command 'push'.")
        self.assertEqual((caught.exception.line, caught.exception.column), (4, 3))

    def test_unknown_command_with_arguments_still_unknown(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("swap a b", 1)
        self.assertEqual(caught.exception.message, "unknown command 'swap'.")

    def test_missing_push_value(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("push_back", 2)
        self.assertEqual(caught.exception.message, "push_back requires an argument.")
        self.assertEqual(caught.exception.column, 10)

    def test_missing_value_column_after_indent(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  push_front   ", 1)
        self.assertEqual(caught.exception.message, "push_front requires an argument.")
        self.assertEqual(caught.exception.column, 13)

    def test_missing_get_argument(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("get", 1)
        self.assertEqual(caught.exception.message, "get requires an argument.")
        self.assertEqual(caught.exception.column, 4)

    def test_extra_argument_to_push(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("push_back a b", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'b'.")
        self.assertEqual(caught.exception.column, 13)

    def test_extra_argument_to_zero_argument_command(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("size  foo", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'foo'.")
        self.assertEqual(caught.exception.column, 7)

    def test_extra_argument_after_korean_value_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("push_back 가나다 다라", 1)
        self.assertEqual(caught.exception.message, "unexpected argument '다라'.")
        self.assertEqual(caught.exception.column, 15)

    def test_unknown_command_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  한글명령", 1)
        self.assertEqual(caught.exception.message, "unknown command '한글명령'.")
        self.assertEqual(caught.exception.column, 3)

    def test_get_invalid_index_column(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  get x", 1)
        self.assertEqual(
            caught.exception.message,
            "invalid index 'x': expected a non-negative integer.",
        )
        self.assertEqual(caught.exception.column, 7)

    def test_get_extra_argument_reported_before_index_check(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("get x y", 1)
        self.assertEqual(caught.exception.message, "unexpected argument 'y'.")


class ParseScriptTests(unittest.TestCase):
    def test_empty_script_has_no_ops(self) -> None:
        self.assertEqual(parse_script(Source("s.dq", [])), [])

    def test_blank_and_comment_lines_skipped(self) -> None:
        source = Source("s.dq", ["# header", "", "  ", "dump", "  # note"])
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], ["dump"])

    def test_line_numbers_count_blank_and_comment_lines(self) -> None:
        source = Source("s.dq", ["# c", "", "dump", "size"])
        ops = parse_script(source)
        self.assertEqual([op.line for op in ops], [3, 4])

    def test_first_error_wins(self) -> None:
        source = Source("s.dq", ["dump", "bogus", "also bad"])
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")

    def test_sample_script_parses(self) -> None:
        folder = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        source = read_script(os.path.join(folder, "samples", "sample.dq"))
        ops = parse_script(source)
        self.assertEqual(len(ops), 14)
        self.assertEqual(ops[0].kind, "push_back")
        self.assertEqual(ops[2].value, "안녕")
        self.assertEqual(ops[-1].kind, "dump")


class ReadScriptTests(unittest.TestCase):
    def setUp(self) -> None:
        self._folder = tempfile.TemporaryDirectory()
        self.folder = self._folder.name

    def tearDown(self) -> None:
        self._folder.cleanup()

    def test_reads_file_with_name(self) -> None:
        path = os.path.join(self.folder, "s.dq")
        with open(path, "wb") as handle:
            handle.write(b"dump\n")
        source = read_script(path)
        self.assertEqual(source.name, path)
        self.assertEqual(source.lines, ["dump"])

    def test_reads_stdin_as_dash(self) -> None:
        source = read_script("-", io.BytesIO(b"size\n"))
        self.assertEqual(source.name, "<stdin>")
        self.assertEqual(source.lines, ["size"])

    def test_missing_file_raises_input_error(self) -> None:
        path = os.path.join(self.folder, "missing.dq")
        with self.assertRaises(InputError) as caught:
            read_script(path)
        self.assertEqual(
            str(caught.exception), f"cannot read '{path}': No such file or directory"
        )

    def test_invalid_utf8_in_file(self) -> None:
        path = os.path.join(self.folder, "bad.dq")
        with open(path, "wb") as handle:
            handle.write(b"dump\n\x80\n")
        with self.assertRaises(InputError) as caught:
            read_script(path)
        self.assertEqual(
            str(caught.exception), f"'{path}' is not valid UTF-8 (byte offset 5)."
        )

    def test_bom_dropped_in_file(self) -> None:
        path = os.path.join(self.folder, "bom.dq")
        with open(path, "wb") as handle:
            handle.write(b"\xef\xbb\xbfdump\n")
        self.assertEqual(read_script(path).lines, ["dump"])

    def test_directory_is_unreadable(self) -> None:
        with self.assertRaises(InputError) as caught:
            read_script(self.folder)
        self.assertIn("cannot read", str(caught.exception))
