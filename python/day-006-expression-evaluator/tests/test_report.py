"""Tests for the text and JSON renderers."""

from __future__ import annotations

import json
import unittest

from exprcalc.report import json_quote, render_json, render_text


class RenderTextTests(unittest.TestCase):
    def test_results_one_per_line(self) -> None:
        self.assertEqual(render_text(["3", "0.5"]), "3\n0.5\n")

    def test_empty_results(self) -> None:
        self.assertEqual(render_text([]), "")


class JsonQuoteTests(unittest.TestCase):
    def test_plain(self) -> None:
        self.assertEqual(json_quote("hello"), '"hello"')

    def test_escapes(self) -> None:
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')
        self.assertEqual(json_quote("a\nb\tc"), '"a\\nb\\tc"')
        self.assertEqual(json_quote("\x01"), '"\\u0001"')

    def test_non_ascii_is_readable(self) -> None:
        self.assertEqual(json_quote("한글"), '"한글"')


class RenderJsonTests(unittest.TestCase):
    def test_results_and_variables(self) -> None:
        text = render_json(["3", "0.5"], {"x": "3", "a": "-2"})
        self.assertEqual(
            text,
            "{\n"
            '  "results": [\n'
            '    "3",\n'
            '    "0.5"\n'
            "  ],\n"
            '  "variables": {\n'
            '    "a": "-2",\n'
            '    "x": "3"\n'
            "  }\n"
            "}\n",
        )

    def test_variables_sorted(self) -> None:
        text = render_json([], {"b": "2", "a": "1", "C": "3"})
        self.assertLess(text.index('"C"'), text.index('"a"'))
        self.assertLess(text.index('"a"'), text.index('"b"'))

    def test_empty(self) -> None:
        self.assertEqual(
            render_json([], {}),
            "{\n" '  "results": [],\n' '  "variables": {}\n' "}\n",
        )

    def test_valid_json(self) -> None:
        parsed = json.loads(render_json(["1.25", "-4"], {"x": "1.25"}))
        self.assertEqual(parsed, {"results": ["1.25", "-4"], "variables": {"x": "1.25"}})


if __name__ == "__main__":
    unittest.main()
