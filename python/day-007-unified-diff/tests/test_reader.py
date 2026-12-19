"""Tests for strict UTF-8 decoding and line splitting."""

from __future__ import annotations

import io
import os
import tempfile
import unittest

from unidiff.errors import InputError
from unidiff.reader import (
    Line,
    STDIN_NAME,
    decode_utf8,
    read_text_file,
    split_lines,
)


class DecodeUtf8Tests(unittest.TestCase):
    def test_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"hello\n", "a"), "hello\n")

    def test_korean_and_emoji(self) -> None:
        text = "안녕하세요 🌟"
        self.assertEqual(decode_utf8(text.encode("utf-8"), "a"), text)

    def test_empty(self) -> None:
        self.assertEqual(decode_utf8(b"", "a"), "")

    def test_one_leading_bom_is_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfDay\n", "a"), "Day\n")

    def test_second_bom_is_kept(self) -> None:
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfDay\n", "a"), "\ufeffDay\n"
        )

    def test_bom_in_the_middle_is_kept(self) -> None:
        self.assertEqual(decode_utf8(b"a\xef\xbb\xbfb", "a"), "a\ufeffb")

    def test_invalid_byte_at_start(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"\xff\n", "in.txt")
        self.assertEqual(
            str(context.exception),
            "'in.txt' is not valid UTF-8 (byte offset 0).",
        )

    def test_invalid_byte_offset_counts_bytes(self) -> None:
        # '한' is three bytes, then a space, then the bad byte at offset 4.
        with self.assertRaises(InputError) as context:
            decode_utf8("한 ".encode("utf-8") + b"\xff", "한글.txt")
        self.assertEqual(
            str(context.exception),
            "'한글.txt' is not valid UTF-8 (byte offset 4).",
        )

    def test_truncated_sequence(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"ab\xe2\x82", "x")
        self.assertIn("byte offset 2", str(context.exception))

    def test_overlong_encoding(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"\xc0\xaf", "x")
        self.assertIn("byte offset 0", str(context.exception))

    def test_surrogate_encoding(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"\xed\xa0\x80", "x")
        self.assertIn("byte offset 0", str(context.exception))

    def test_continuation_without_lead(self) -> None:
        with self.assertRaises(InputError) as context:
            decode_utf8(b"\x80", "x")
        self.assertIn("byte offset 0", str(context.exception))


class SplitLinesTests(unittest.TestCase):
    def test_empty_text_has_no_lines(self) -> None:
        self.assertEqual(split_lines(""), [])

    def test_single_line_without_newline(self) -> None:
        self.assertEqual(split_lines("abc"), [Line("abc", False)])

    def test_single_line_with_lf(self) -> None:
        self.assertEqual(split_lines("abc\n"), [Line("abc", True)])

    def test_two_lines_with_lf(self) -> None:
        self.assertEqual(split_lines("a\nb\n"), [Line("a", True), Line("b", True)])

    def test_last_line_without_newline(self) -> None:
        self.assertEqual(split_lines("a\nb"), [Line("a", True), Line("b", False)])

    def test_crlf_is_one_terminator(self) -> None:
        self.assertEqual(
            split_lines("a\r\nb\r\n"), [Line("a", True), Line("b", True)]
        )

    def test_bare_cr_is_a_terminator(self) -> None:
        self.assertEqual(split_lines("a\rb\r"), [Line("a", True), Line("b", True)])

    def test_mixed_terminators(self) -> None:
        self.assertEqual(
            split_lines("a\r\nb\rc\nd"),
            [Line("a", True), Line("b", True), Line("c", True), Line("d", False)],
        )

    def test_only_a_newline_is_one_empty_line(self) -> None:
        self.assertEqual(split_lines("\n"), [Line("", True)])

    def test_only_a_crlf_is_one_empty_line(self) -> None:
        self.assertEqual(split_lines("\r\n"), [Line("", True)])

    def test_two_newlines_are_two_empty_lines(self) -> None:
        self.assertEqual(
            split_lines("\n\n"), [Line("", True), Line("", True)]
        )

    def test_blank_line_between_text(self) -> None:
        self.assertEqual(
            split_lines("a\n\nb\n"),
            [Line("a", True), Line("", True), Line("b", True)],
        )

    def test_crlf_then_bare_cr(self) -> None:
        self.assertEqual(
            split_lines("a\r\n\rb"), [Line("a", True), Line("", True), Line("b", False)]
        )

    def test_unicode_text(self) -> None:
        self.assertEqual(
            split_lines("한글\n🌟\n"), [Line("한글", True), Line("🌟", True)]
        )

    def test_empty_first_line(self) -> None:
        self.assertEqual(split_lines("\na"), [Line("", True), Line("a", False)])

    def test_cr_at_end_without_lf(self) -> None:
        self.assertEqual(split_lines("a\r"), [Line("a", True)])


class ReadTextFileTests(unittest.TestCase):
    def test_file_is_read_and_split(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "sample.txt")
            with open(path, "wb") as handle:
                handle.write(b"\xef\xbb\xbfa\r\nb")
            text_file = read_text_file(path)
        self.assertEqual(text_file.name, path)
        self.assertEqual(text_file.lines, [Line("a", True), Line("b", False)])

    def test_stdin_is_named(self) -> None:
        stream = io.BytesIO(b"one\ntwo\n")
        text_file = read_text_file("-", stream)
        self.assertEqual(text_file.name, STDIN_NAME)
        self.assertEqual(text_file.lines, [Line("one", True), Line("two", True)])

    def test_stdin_invalid_utf8_names_stdin(self) -> None:
        with self.assertRaises(InputError) as context:
            read_text_file("-", io.BytesIO(b"a\n\xff"))
        self.assertEqual(
            str(context.exception),
            "'<stdin>' is not valid UTF-8 (byte offset 2).",
        )

    def test_missing_file(self) -> None:
        with self.assertRaises(InputError) as context:
            read_text_file("/nonexistent/definitely/missing.txt")
        self.assertIn("cannot read '/nonexistent/definitely/missing.txt'", str(context.exception))
        self.assertIn("No such file or directory", str(context.exception))

    def test_empty_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "empty.txt")
            with open(path, "wb") as handle:
                handle.write(b"")
            text_file = read_text_file(path)
        self.assertEqual(text_file.lines, [])

    def test_korean_file_name_kept_as_given(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "이전.txt")
            with open(path, "wb") as handle:
                handle.write("가\n".encode("utf-8"))
            text_file = read_text_file(path)
        self.assertEqual(text_file.name, path)
        self.assertEqual(text_file.lines, [Line("가", True)])


if __name__ == "__main__":
    unittest.main()
