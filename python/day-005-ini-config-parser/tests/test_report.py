"""The output format: the text report, the JSON report and a selected value."""

from __future__ import annotations

import unittest

from iniconf.config import merge
from iniconf.parser import parse_document
from iniconf.report import json_quote, render_json, render_text, render_value
from iniconf.summary import summarize
from iniconf.values import infer, string


def report(text, *layers):
    documents = [parse_document(layer, f"config{index}.ini")
                 for index, layer in enumerate((text,) + layers, start=1)]
    return summarize(merge(documents))


SMALL = "name = demo\n[server]\nport = 8080\ndebug = true\n"


class TextReportTests(unittest.TestCase):
    def test_exact_output(self):
        self.assertEqual(render_text(report(SMALL)), (
            "source           config1.ini\n"
            "sections         1\n"
            "keys             3\n"
            "  global         1\n"
            "  section        2\n"
            "integers         1\n"
            "decimals         0\n"
            "booleans         1\n"
            "strings          1\n"
            "overrides        0\n"
            'longestKey       12  "server.debug"\n'
            'longestValue     4  "demo"\n'
            "section          (global) 1 key\n"
            "section          [server] 2 keys\n"
        ))

    def test_one_source_line_per_layer(self):
        text = render_text(report(SMALL, "[server]\nport = 9090"))
        self.assertTrue(text.startswith(
            "source           config1.ini\nsource           config2.ini\n"))

    def test_overrides_are_shown(self):
        text = render_text(report(SMALL, "[server]\nport = 9090"))
        self.assertIn("overrides        1\n", text)

    def test_an_empty_configuration_has_dashes(self):
        text = render_text(report(""))
        self.assertIn("longestKey       -\n", text)
        self.assertIn("longestValue     -\n", text)
        self.assertNotIn("section          ", text)

    def test_plural_and_singular(self):
        text = render_text(report("[a]\nx = 1\n[b]\ny = 2\nz = 3"))
        self.assertIn("section          [a] 1 key\n", text)
        self.assertIn("section          [b] 2 keys\n", text)

    def test_korean_text_is_not_escaped(self):
        text = render_text(report('a = "안녕"'))
        self.assertIn('longestValue     2  "안녕"', text)

    def test_a_quote_in_a_value_is_escaped(self):
        text = render_text(report('a = \'say "hi"\'', ""))
        self.assertIn('longestValue     8  "say \\"hi\\""', text)

    def test_the_report_ends_with_one_newline(self):
        text = render_text(report(SMALL))
        self.assertTrue(text.endswith("keys\n"))
        self.assertFalse(text.endswith("\n\n"))


class JsonReportTests(unittest.TestCase):
    def test_exact_output(self):
        self.assertEqual(render_json(report(SMALL)), (
            "{\n"
            '  "sources": ["config1.ini"],\n'
            '  "sectionCount": 1,\n'
            '  "keyCount": 3,\n'
            '  "globalKeyCount": 1,\n'
            '  "sectionKeyCount": 2,\n'
            '  "typeCounts": {"integer": 1, "decimal": 0, "boolean": 1, "string": 1},\n'
            '  "overrides": 0,\n'
            '  "longestKey": {"path": "server.debug", "length": 12},\n'
            '  "longestValue": {"text": "demo", "length": 4},\n'
            '  "sections": [\n'
            '    {"name": null, "keys": 1},\n'
            '    {"name": "server", "keys": 2}\n'
            "  ]\n"
            "}\n"
        ))

    def test_two_sources(self):
        text = render_json(report(SMALL, SMALL))
        self.assertIn('"sources": ["config1.ini", "config2.ini"],', text)

    def test_an_empty_configuration(self):
        text = render_json(report(""))
        self.assertIn('"longestKey": null,', text)
        self.assertIn('"longestValue": null,', text)
        self.assertIn('"sections": []\n', text)

    def test_a_cut_preview_is_not_used_in_json(self):
        long_text = "x" * 40
        text = render_json(report(f"a = {long_text}"))
        self.assertIn('"longestValue": {"text": "' + long_text + '", "length": 40}', text)


class ValueTests(unittest.TestCase):
    def test_string_is_printed_decoded(self):
        self.assertEqual(render_value(string("hello"), False), "hello\n")

    def test_string_with_json_is_quoted(self):
        self.assertEqual(render_value(string("hello"), True), '"hello"\n')

    def test_string_with_a_newline(self):
        self.assertEqual(render_value(string("a\nb"), False), "a\nb\n")
        self.assertEqual(render_value(string("a\nb"), True), '"a\\nb"\n')

    def test_integer(self):
        self.assertEqual(render_value(infer("42"), False), "42\n")
        self.assertEqual(render_value(infer("42"), True), "42\n")

    def test_decimal_keeps_its_literal(self):
        self.assertEqual(render_value(infer("1.500"), True), "1.500\n")

    def test_boolean(self):
        self.assertEqual(render_value(infer("false"), False), "false\n")
        self.assertEqual(render_value(infer("false"), True), "false\n")

    def test_a_number_like_string_stays_quoted_in_json(self):
        self.assertEqual(render_value(string("42"), True), '"42"\n')

    def test_korean_string_with_json_keeps_the_text_readable(self):
        self.assertEqual(render_value(string("안성호"), True), '"안성호"\n')


class QuoteTests(unittest.TestCase):
    def test_quote_and_backslash(self):
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')

    def test_control_characters(self):
        self.assertEqual(json_quote("\n\r\t\b\f"), '"\\n\\r\\t\\b\\f"')

    def test_other_control_characters_use_four_hex_digits(self):
        self.assertEqual(json_quote("\x01\x1f"), '"\\u0001\\u001f"')

    def test_del_is_not_escaped(self):
        self.assertEqual(json_quote("\x7f"), '"\x7f"')

    def test_non_ascii_is_kept(self):
        self.assertEqual(json_quote("안😀"), '"안😀"')

    def test_nul_is_escaped(self):
        self.assertEqual(json_quote("\0"), '"\\u0000"')


if __name__ == "__main__":
    unittest.main()
