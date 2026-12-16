"""The text and JSON renderers, byte for byte."""

from __future__ import annotations

import unittest

from jsonread.parser import parse_json
from jsonread.report import (
    json_quote,
    render_compact,
    render_summary_json,
    render_summary_text,
)
from jsonread.summary import summarize

DOC = '{"a": [1, "hello", true], "b": null, "c": {"d": 2.5}}'


class QuoteTests(unittest.TestCase):
    def test_plain(self):
        self.assertEqual(json_quote("hello"), '"hello"')

    def test_non_ascii_stays_readable(self):
        self.assertEqual(json_quote("안성호"), '"안성호"')

    def test_quote_and_backslash(self):
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')

    def test_named_escapes(self):
        self.assertEqual(json_quote("\b\f\n\r\t"), '"\\b\\f\\n\\r\\t"')

    def test_other_control_characters(self):
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')

    def test_del_and_slash_are_not_escaped(self):
        self.assertEqual(json_quote("\x7f/"), '"\x7f/"')


class CompactTests(unittest.TestCase):
    def test_object(self):
        self.assertEqual(render_compact(parse_json('{"a": 1, "b": 2}')), '{"a":1,"b":2}')

    def test_array(self):
        self.assertEqual(render_compact(parse_json("[1, 2, 3]")), "[1,2,3]")

    def test_nested(self):
        self.assertEqual(
            render_compact(parse_json('{"a": [true, null, "x\\ny"]}')),
            '{"a":[true,null,"x\\ny"]}',
        )

    def test_number_literal_is_preserved(self):
        self.assertEqual(render_compact(parse_json("1.50e+02")), "1.50e+02")

    def test_string_root(self):
        self.assertEqual(render_compact(parse_json('"a\\"b"')), '"a\\"b"')


class SummaryTextTests(unittest.TestCase):
    def test_full_report(self):
        summary = summarize(
            parse_json('{"s": "hi", "n": 1, "b": true, "z": null, "a": [2]}'),
            "doc.json",
        )
        expected = (
            "input         doc.json\n"
            "root          object\n"
            "depth         3\n"
            "nodes         7\n"
            "  object      1\n"
            "  array       1\n"
            "  string      1\n"
            "  number      2\n"
            "  boolean     1\n"
            "  null        1\n"
            "longestString 2  \"hi\"\n"
            "minNumber     1\n"
            "maxNumber     2\n"
        )
        self.assertEqual(render_summary_text(summary), expected)

    def test_no_strings_and_no_numbers(self):
        summary = summarize(parse_json("[true, null]"), "<stdin>")
        text = render_summary_text(summary)
        self.assertIn('longestString -\n', text)
        self.assertIn("minNumber     -\n", text)
        self.assertIn("maxNumber     -\n", text)

    def test_string_with_quotes_is_escaped_in_preview(self):
        summary = summarize(parse_json('"a\\"b"'), "x.json")
        self.assertIn('longestString 3  "a\\"b"\n', render_summary_text(summary))

    def test_every_line_ends_with_newline(self):
        summary = summarize(parse_json("1"), "x.json")
        text = render_summary_text(summary)
        self.assertTrue(text.endswith("\n"))
        self.assertFalse(text.endswith("\n\n"))


class SummaryJsonTests(unittest.TestCase):
    def test_full_report(self):
        summary = summarize(parse_json(DOC), "samples/sample.json")
        expected = (
            "{\n"
            '  "input": "samples/sample.json",\n'
            '  "root": "object",\n'
            '  "depth": 3,\n'
            '  "nodes": 8,\n'
            '  "counts": {"object": 2, "array": 1, "string": 1, "number": 2, '
            '"boolean": 1, "null": 1},\n'
            '  "longestString": {"length": 5, "preview": "hello"},\n'
            '  "minNumber": "1",\n'
            '  "maxNumber": "2.5"\n'
            "}\n"
        )
        self.assertEqual(render_summary_json(summary), expected)

    def test_nulls_when_absent(self):
        summary = summarize(parse_json("true"), "x.json")
        text = render_summary_json(summary)
        self.assertIn('  "longestString": null,\n', text)
        self.assertIn('  "minNumber": null,\n', text)
        self.assertIn('  "maxNumber": null\n', text)

    def test_input_name_is_quoted(self):
        summary = summarize(parse_json("1"), 'a "b".json')
        self.assertIn('  "input": "a \\"b\\".json",\n', render_summary_json(summary))

    def test_preview_is_escaped(self):
        summary = summarize(parse_json('"a\\nb"'), "x.json")
        self.assertIn('"preview": "a\\nb"', render_summary_json(summary))


if __name__ == "__main__":
    unittest.main()
