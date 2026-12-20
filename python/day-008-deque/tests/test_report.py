"""Tests for the exact bytes of the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from dequeops.engine import execute, format_contents
from dequeops.report import json_quote, render_json, render_stats
from dequeops.script import Source, parse_script


def run(lines, backend="array", limit=None):
    return execute(parse_script(Source("s.dq", lines)), backend, limit)


class JsonQuoteTests(unittest.TestCase):
    def test_plain(self) -> None:
        self.assertEqual(json_quote("abc"), '"abc"')

    def test_korean_stays_readable(self) -> None:
        self.assertEqual(json_quote("안녕"), '"안녕"')

    def test_emoji_stays_readable(self) -> None:
        self.assertEqual(json_quote("👋"), '"👋"')

    def test_quote_and_backslash(self) -> None:
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')

    def test_control_characters(self) -> None:
        self.assertEqual(json_quote("\b\f\n\r\t"), '"\\b\\f\\n\\r\\t"')

    def test_other_control_character_uses_u_escape(self) -> None:
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')

    def test_del_is_not_escaped(self) -> None:
        self.assertEqual(json_quote("\x7f"), '"\x7f"')


class StatsReportTests(unittest.TestCase):
    def test_array_stats_exact(self) -> None:
        result = run(["push_back a", "push_front b", "size"], "array")
        expected = (
            "backend         array\n"
            "capacity        8\n"
            "limit           none\n"
            "size            2\n"
            "peakSize        2\n"
            "operations      3\n"
            "pushes          2\n"
            "pops            0\n"
            "reallocations   0\n"
            "nodes           -\n"
            "contents        [b, a]\n"
        )
        self.assertEqual(render_stats(result), expected)

    def test_list_stats_exact(self) -> None:
        result = run(["push_back a", "push_front b", "size"], "list")
        expected = (
            "backend         list\n"
            "capacity        -\n"
            "limit           none\n"
            "size            2\n"
            "peakSize        2\n"
            "operations      3\n"
            "pushes          2\n"
            "pops            0\n"
            "reallocations   0\n"
            "nodes           2\n"
            "contents        [b, a]\n"
        )
        self.assertEqual(render_stats(result), expected)

    def test_stats_with_limit_and_reallocations(self) -> None:
        lines = [f"push_back v{i}" for i in range(9)]
        result = run(lines, "array", limit=10)
        text = render_stats(result)
        self.assertIn("capacity        10\n", text)
        self.assertIn("limit           10\n", text)
        self.assertIn("reallocations   1\n", text)

    def test_stats_empty_contents(self) -> None:
        text = render_stats(run([]))
        self.assertIn("contents        []\n", text)

    def test_stats_contains_korean_contents(self) -> None:
        text = render_stats(run(["push_back 안녕", "push_front 👋"]))
        self.assertIn("contents        [👋, 안녕]\n", text)

    def test_stats_keys_are_padded_to_fourteen(self) -> None:
        for row in render_stats(run([])).splitlines():
            self.assertEqual(row[14:16], "  ")
            self.assertNotEqual(row[0], " ")


class JsonReportTests(unittest.TestCase):
    def test_array_json_exact(self) -> None:
        result = run(["push_back a", "push_front b"], "array")
        expected = (
            "{\n"
            '  "backend": "array",\n'
            '  "capacity": 8,\n'
            '  "limit": null,\n'
            '  "size": 2,\n'
            '  "peakSize": 2,\n'
            '  "operations": 2,\n'
            '  "pushes": 2,\n'
            '  "pops": 0,\n'
            '  "reallocations": 0,\n'
            '  "nodes": null,\n'
            '  "contents": [\n'
            '    "b",\n'
            '    "a"\n'
            "  ]\n"
            "}\n"
        )
        self.assertEqual(render_json(result), expected)

    def test_list_json_exact(self) -> None:
        result = run(["push_back a"], "list", limit=3)
        expected = (
            "{\n"
            '  "backend": "list",\n'
            '  "capacity": null,\n'
            '  "limit": 3,\n'
            '  "size": 1,\n'
            '  "peakSize": 1,\n'
            '  "operations": 1,\n'
            '  "pushes": 1,\n'
            '  "pops": 0,\n'
            '  "reallocations": 0,\n'
            '  "nodes": 1,\n'
            '  "contents": [\n'
            '    "a"\n'
            "  ]\n"
            "}\n"
        )
        self.assertEqual(render_json(result), expected)

    def test_empty_contents_stays_on_one_line(self) -> None:
        text = render_json(run([]))
        self.assertIn('  "contents": []\n', text)

    def test_json_is_valid_and_round_trips(self) -> None:
        result = run(["push_back 안녕", "push_front 👋", "pop_back"], "list")
        parsed = json.loads(render_json(result))
        self.assertEqual(parsed["backend"], "list")
        self.assertEqual(parsed["contents"], ["👋"])
        self.assertEqual(parsed["pops"], 1)
        self.assertIsNone(parsed["capacity"])
        self.assertEqual(parsed["nodes"], 1)

    def test_json_escapes_special_characters(self) -> None:
        result = run(['push_back a"b', "push_back c\\d", "push_back e\x01f"])
        text = render_json(result)
        self.assertIn('    "a\\"b",\n', text)
        self.assertIn('    "c\\\\d",\n', text)
        self.assertIn('    "e\\u0001f"\n', text)
        json.loads(text)

    def test_json_escapes_nul_in_value(self) -> None:
        result = run(["push_back a\x00b"])
        text = render_json(result)
        self.assertIn('    "a\\u0000b"\n', text)
        self.assertEqual(json.loads(text)["contents"], ["a\x00b"])

    def test_stats_and_json_end_with_newline(self) -> None:
        result = run(["dump"])
        self.assertTrue(render_stats(result).endswith("\n"))
        self.assertTrue(render_json(result).endswith("\n"))
        self.assertEqual(format_contents(result.contents), "[]")
