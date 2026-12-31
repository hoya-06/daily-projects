"""Tests for reading scripts, decoding UTF-8 and parsing lines into ops."""

from __future__ import annotations

import unittest

from nqueensops.errors import InputError, ScriptError
from nqueensops.script import (
    Op,
    Source,
    decode_utf8,
    parse_line,
    parse_script,
    split_lines,
)


class DecodeAndSplitTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(decode_utf8(b"size 4\nsolve\n", "t"), "size 4\nsolve\n")

    def test_one_leading_bom_dropped(self) -> None:
        self.assertEqual(decode_utf8(b"\xef\xbb\xbfsolve\n", "t"), "solve\n")

    def test_double_bom_keeps_second(self) -> None:
        self.assertEqual(
            decode_utf8(b"\xef\xbb\xbf\xef\xbb\xbfsolve\n", "t"), "\ufeffsolve\n"
        )

    def test_invalid_utf8_reports_byte_offset(self) -> None:
        with self.assertRaises(InputError) as caught:
            decode_utf8(b"solve\n\xff", "script.nq")
        self.assertEqual(
            str(caught.exception),
            "'script.nq' is not valid UTF-8 (byte offset 6).",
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
        self.assertEqual(parse_line("count", 1), Op("count", 1, 1))
        self.assertEqual(parse_line("dump", 1), Op("dump", 1, 1))
        self.assertEqual(parse_line("clear", 1), Op("clear", 1, 1))
        self.assertEqual(parse_line("  solve  \t", 1), Op("solve", 1, 3))
        self.assertEqual(parse_line("size 5", 1), Op("size", 1, 1, number=5))
        self.assertEqual(parse_line("size 016", 1), Op("size", 1, 1, number=16))
        self.assertEqual(
            parse_line("place 3 7", 1), Op("place", 1, 1, row=3, col=7)
        )
        self.assertEqual(
            parse_line("remove 0 15", 1), Op("remove", 1, 1, row=0, col=15)
        )
        self.assertEqual(parse_line("list", 1), Op("list", 1, 1, number=10))
        self.assertEqual(parse_line("list 1", 1), Op("list", 1, 1, number=1))
        self.assertEqual(parse_line("list 1000", 1), Op("list", 1, 1, number=1000))

    def test_whitespace_between_tokens(self) -> None:
        self.assertEqual(
            parse_line("\tplace\t 2 \t 3 ", 4), Op("place", 4, 2, row=2, col=3)
        )

    def test_unknown_command_with_column_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  solvé", 2)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (2, 3))
        self.assertEqual(exc.message, "unknown command 'solvé'.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("가 solve", 1)
        self.assertEqual(caught.exception.column, 1)
        self.assertEqual(caught.exception.message, "unknown command '가'.")

    def test_missing_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("size", 2)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (2, 5))
        self.assertEqual(exc.message, "size requires an argument.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("place 1", 7)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (7, 6))
        self.assertEqual(exc.message, "place requires 2 arguments.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("remove   ", 1)
        self.assertEqual(caught.exception.message, "remove requires 2 arguments.")

    def test_extra_arguments(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("solve now", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 7))
        self.assertEqual(exc.message, "unexpected argument 'now'.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("place 1 2 3", 1)
        self.assertEqual(caught.exception.column, 11)
        self.assertEqual(caught.exception.message, "unexpected argument '3'.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("list 5 6", 1)
        self.assertEqual(caught.exception.column, 8)
        self.assertEqual(caught.exception.message, "unexpected argument '6'.")

    def test_size_validation(self) -> None:
        for token, message in (
            ("x", "invalid size 'x': expected a non-negative integer."),
            ("-1", "invalid size '-1': expected a non-negative integer."),
            ("1.5", "invalid size '1.5': expected a non-negative integer."),
            ("+3", "invalid size '+3': expected a non-negative integer."),
            ("17", "invalid size '17': exceeds 16."),
            ("99999999999999999999", "invalid size '99999999999999999999': exceeds 16."),
            ("0", "invalid size '0': must be at least 1."),
            ("000", "invalid size '000': must be at least 1."),
        ):
            with self.subTest(token=token):
                with self.assertRaises(ScriptError) as caught:
                    parse_line(f"  size {token}", 1)
                exc = caught.exception
                self.assertEqual((exc.line, exc.column), (1, 8))
                self.assertEqual(exc.message, message)

    def test_index_validation(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("place 16 0", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 7))
        self.assertEqual(exc.message, "invalid row '16': exceeds 15.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("place 0 x", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 9))
        self.assertEqual(exc.message, "invalid column 'x': expected a non-negative integer.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("remove -1 0", 1)
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 8))
        self.assertEqual(exc.message, "invalid row '-1': expected a non-negative integer.")

        with self.assertRaises(ScriptError) as caught:
            parse_line("remove 0 99", 1)
        self.assertEqual(caught.exception.message, "invalid column '99': exceeds 15.")

    def test_limit_validation(self) -> None:
        for token, message in (
            ("0", "invalid limit '0': must be at least 1."),
            ("1001", "invalid limit '1001': exceeds 1000."),
            ("x", "invalid limit 'x': expected a non-negative integer."),
            ("-5", "invalid limit '-5': expected a non-negative integer."),
        ):
            with self.subTest(token=token):
                with self.assertRaises(ScriptError) as caught:
                    parse_line(f"list {token}", 1)
                exc = caught.exception
                self.assertEqual((exc.line, exc.column), (1, 6))
                self.assertEqual(exc.message, message)

    def test_unicode_column_of_token(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_line("  list 0", 1)
        self.assertEqual(caught.exception.column, 8)
        with self.assertRaises(ScriptError) as caught:
            parse_line("\tplace\t0\t가나", 1)
        self.assertEqual(caught.exception.column, 10)
        self.assertEqual(
            caught.exception.message,
            "invalid column '가나': expected a non-negative integer.",
        )


class ParseScriptTests(unittest.TestCase):
    def test_whole_script(self) -> None:
        source = Source(
            "s.nq",
            split_lines("# hi\nsize 4\n\nplace 0 1\nsolve\nlist\ncount\ndump\nclear\n"),
        )
        ops = parse_script(source)
        self.assertEqual([op.kind for op in ops], [
            "size", "place", "solve", "list", "count", "dump", "clear"
        ])
        self.assertEqual(ops[0].line, 2)
        self.assertEqual(ops[3].number, 10)

    def test_first_error_stops_parse(self) -> None:
        source = Source("s.nq", split_lines("size 4\nbogus\nsize 99\n"))
        with self.assertRaises(ScriptError) as caught:
            parse_script(source)
        self.assertEqual(caught.exception.line, 2)

    def test_empty_source(self) -> None:
        self.assertEqual(parse_script(Source("s.nq", [])), [])


if __name__ == "__main__":
    unittest.main()
