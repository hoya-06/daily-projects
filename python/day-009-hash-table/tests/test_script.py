"""Tests for reading, decoding, splitting and parsing operation scripts."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from hashops.errors import InputError, ScriptError
from hashops.script import (
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    read_script,
    split_lines,
)


class DecodeTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"put a 1\n", "s.ht"), "put a 1\n")

    def test_korean_decodes(self) -> None:
        self.assertEqual(decode_utf8("안녕\n".encode("utf-8"), "s.ht"), "안녕\n")

    def test_one_leading_bom_is_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfput a 1\n", "s.ht"), "put a 1\n")

    def test_only_one_bom_is_dropped(self) -> None:
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfput a 1\n", "s.ht"),
            "\ufeffput a 1\n",
        )

    def test_invalid_byte_offset(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"put a 1\n\xff\n", "s.ht")
        self.assertEqual(
            str(context.exception),
            "'s.ht' is not valid UTF-8 (byte offset 8).",
        )

    def test_invalid_sequence_after_korean(self) -> None:
        data = "put 안녕 1\n".encode("utf-8") + b"\x80"
        with self.assertRaises(InputError) as context:
            decode_utf8(data, "<stdin>")
        self.assertEqual(
            str(context.exception),
            "'<stdin>' is not valid UTF-8 (byte offset 13).",
        )

    def test_truncated_sequence(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"\xea\xb0", "s.ht")
        self.assertEqual(
            str(context.exception),
            "'s.ht' is not valid UTF-8 (byte offset 0).",
        )


class SplitLinesTests(unittest.TestCase):
    def test_lf(self) -> None:
        self.assertEqual(split_lines("a\nb\n"), ["a", "b"])

    def test_no_trailing_newline(self) -> None:
        self.assertEqual(split_lines("a\nb"), ["a", "b"])

    def test_crlf(self) -> None:
        self.assertEqual(split_lines("a\r\nb\r\n"), ["a", "b"])

    def test_bare_cr(self) -> None:
        self.assertEqual(split_lines("a\rb\r"), ["a", "b"])

    def test_mixed(self) -> None:
        self.assertEqual(split_lines("a\r\nb\rc\nd"), ["a", "b", "c", "d"])

    def test_empty(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_only_terminators(self) -> None:
        self.assertEqual(split_lines("\n\r\n\r"), ["", "", ""])

    def test_empty_lines_kept(self) -> None:
        self.assertEqual(split_lines("a\n\nb\n"), ["a", "", "b"])


class ParseLineTests(unittest.TestCase):
    def test_put(self) -> None:
        op = parse_line("put name Ada", 1)
        self.assertEqual(op, Op("put", 1, 1, "name", "Ada"))

    def test_put_with_tabs_and_spaces(self) -> None:
        op = parse_line("\t put\tname \t Ada  ", 2)
        self.assertEqual(op, Op("put", 2, 3, "name", "Ada"))

    def test_get(self) -> None:
        self.assertEqual(parse_line("get name", 1), Op("get", 1, 1, "name", None))

    def test_delete(self) -> None:
        self.assertEqual(parse_line("delete name", 1), Op("delete", 1, 1, "name", None))

    def test_has(self) -> None:
        self.assertEqual(parse_line("has name", 1), Op("has", 1, 1, "name", None))

    def test_hash(self) -> None:
        self.assertEqual(parse_line("hash name", 1), Op("hash", 1, 1, "name", None))

    def test_zero_argument_commands(self) -> None:
        for command in ["size", "empty", "clear", "keys", "load", "dump"]:
            self.assertEqual(parse_line(command, 1), Op(command, 1, 1))

    def test_comment_line(self) -> None:
        self.assertIsNone(parse_line("# put a 1", 1))

    def test_indented_comment(self) -> None:
        self.assertIsNone(parse_line("   \t# comment", 1))

    def test_blank_line(self) -> None:
        self.assertIsNone(parse_line("", 1))
        self.assertIsNone(parse_line("  \t ", 1))

    def test_hash_is_allowed_inside_tokens(self) -> None:
        self.assertEqual(parse_line("put #tag a#b", 1), Op("put", 1, 1, "#tag", "a#b"))

    def test_hash_after_command_is_key(self) -> None:
        self.assertEqual(parse_line("get #tag", 1), Op("get", 1, 1, "#tag", None))

    def test_equals_allowed_inside_tokens(self) -> None:
        self.assertEqual(parse_line("put a=b c=d", 1), Op("put", 1, 1, "a=b", "c=d"))

    def test_unicode_tokens(self) -> None:
        self.assertEqual(
            parse_line("put 👋 반가워", 1), Op("put", 1, 1, "👋", "반가워")
        )

    def test_unknown_command(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("  push a 1", 1)
        self.assertEqual(context.exception.line, 1)
        self.assertEqual(context.exception.column, 3)
        self.assertEqual(context.exception.message, "unknown command 'push'.")

    def test_unknown_korean_command_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("  한글명령", 4)
        self.assertEqual(context.exception.line, 4)
        self.assertEqual(context.exception.column, 3)
        self.assertEqual(context.exception.message, "unknown command '한글명령'.")

    def test_put_requires_two_arguments(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("put", 1)
        self.assertEqual(context.exception.column, 4)
        self.assertEqual(context.exception.message, "put requires two arguments.")

    def test_put_with_one_argument(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("  put key", 2)
        self.assertEqual(context.exception.line, 2)
        self.assertEqual(context.exception.column, 6)
        self.assertEqual(context.exception.message, "put requires two arguments.")

    def test_put_with_three_arguments_points_at_the_third(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("put a b c", 1)
        self.assertEqual(context.exception.column, 9)
        self.assertEqual(context.exception.message, "unexpected argument 'c'.")

    def test_get_requires_an_argument(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("get", 1)
        self.assertEqual(context.exception.column, 4)
        self.assertEqual(context.exception.message, "get requires an argument.")

    def test_get_with_two_arguments_points_at_the_second(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("get a b", 1)
        self.assertEqual(context.exception.column, 7)
        self.assertEqual(context.exception.message, "unexpected argument 'b'.")

    def test_delete_requires_an_argument(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("  delete  ", 3)
        self.assertEqual(context.exception.line, 3)
        self.assertEqual(context.exception.column, 9)
        self.assertEqual(context.exception.message, "delete requires an argument.")

    def test_extra_argument_on_zero_argument_command(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("size foo", 1)
        self.assertEqual(context.exception.column, 6)
        self.assertEqual(context.exception.message, "unexpected argument 'foo'.")

    def test_extra_argument_column_counts_code_points(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("put 👋 값 extra", 1)
        # "put 👋 값 " is 8 code points, so "extra" starts at column 9.
        self.assertEqual(context.exception.column, 9)
        self.assertEqual(context.exception.message, "unexpected argument 'extra'.")

    def test_missing_argument_column_after_emoji_key(self) -> None:
        with self.assertRaises(ScriptError) as context:
            parse_line("  put 👋", 1)
        self.assertEqual(context.exception.message, "put requires two arguments.")
        self.assertEqual(context.exception.column, 6)


class ParseScriptTests(unittest.TestCase):
    def test_line_numbers_count_comments_and_blanks(self) -> None:
        source = Source("s.ht", ["# header", "", "put a 1", "  # note", "get a"])
        ops = parse_script(source)
        self.assertEqual([op.line for op in ops], [3, 5])

    def test_empty_source(self) -> None:
        self.assertEqual(parse_script(Source("s.ht", [])), [])

    def test_first_error_stops_the_parse(self) -> None:
        source = Source("s.ht", ["put a 1", "bogus", "get"])
        with self.assertRaises(ScriptError) as context:
            parse_script(source)
        self.assertEqual(context.exception.line, 2)


class ReadScriptTests(unittest.TestCase):
    def setUp(self) -> None:
        self._folder = tempfile.TemporaryDirectory()
        self.folder = self._folder.name

    def tearDown(self) -> None:
        self._folder.cleanup()

    def test_reads_file(self) -> None:
        path = os.path.join(self.folder, "s.ht")
        with open(path, "wb") as handle:
            handle.write(b"put a 1\r\nget a\r")
        source = read_script(path)
        self.assertEqual(source.name, path)
        self.assertEqual(source.lines, ["put a 1", "get a"])

    def test_reads_stdin(self) -> None:
        source = read_script("-", io.BytesIO(b"put a 1\nsize\n"))
        self.assertEqual(source.name, "<stdin>")
        self.assertEqual(source.lines, ["put a 1", "size"])

    def test_missing_file(self) -> None:
        path = os.path.join(self.folder, "nope.ht")
        with self.assertRaises(InputError) as context:
            read_script(path)
        self.assertEqual(
            str(context.exception),
            f"cannot read '{path}': No such file or directory",
        )

    def test_directory_as_script(self) -> None:
        with self.assertRaises(InputError) as context:
            read_script(self.folder)
        self.assertIn(f"cannot read '{self.folder}':", str(context.exception))

    def test_invalid_utf8_in_file(self) -> None:
        path = os.path.join(self.folder, "bad.ht")
        with open(path, "wb") as handle:
            handle.write(b"size\n\xff\n")
        with self.assertRaises(InputError) as context:
            read_script(path)
        self.assertEqual(
            str(context.exception),
            f"'{path}' is not valid UTF-8 (byte offset 5).",
        )


if __name__ == "__main__":
    unittest.main()
