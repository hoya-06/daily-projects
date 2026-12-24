"""Tests for the --stats and --json report renderers."""

from __future__ import annotations

import json
import unittest

from trieops.engine import execute
from trieops.report import KEY_WIDTH, json_quote, render_json, render_stats
from trieops.script import Source, parse_script


def run_text(text: str):
    return execute(parse_script(Source("script", text.splitlines())))


class JsonQuoteTests(unittest.TestCase):
    def test_plain_text(self) -> None:
        self.assertEqual(json_quote("hello"), '"hello"')

    def test_quotes_and_backslashes(self) -> None:
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')

    def test_control_characters(self) -> None:
        self.assertEqual(json_quote("\n\r\t\b\f"), '"\\n\\r\\t\\b\\f"')
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')

    def test_non_ascii_stays_readable(self) -> None:
        self.assertEqual(json_quote("안녕 👋"), '"안녕 👋"')

    def test_round_trip_through_json_parser(self) -> None:
        text = 'a"b\\c\n\x00안녕'
        self.assertEqual(json.loads(json_quote(text)), text)


class StatsReportTests(unittest.TestCase):
    def test_key_width_constant(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)

    def test_all_rows_present_in_order(self) -> None:
        result = run_text("insert app\ninsert apple\ncontains app\n")
        lines = render_stats(result).splitlines()
        keys = [line[:KEY_WIDTH].strip() for line in lines]
        self.assertEqual(
            keys,
            [
                "size",
                "peakSize",
                "nodes",
                "peakNodes",
                "height",
                "operations",
                "inserts",
                "duplicates",
                "deletes",
                "prunedNodes",
                "lookups",
                "builds",
                "charsVisited",
                "words",
            ],
        )

    def test_rows_are_padded_to_twenty_columns_and_two_spaces(self) -> None:
        result = run_text("insert app\n")
        for line in render_stats(result).splitlines():
            self.assertEqual(line[KEY_WIDTH:KEY_WIDTH + 2], "  ")
            self.assertEqual(line[KEY_WIDTH - 1], " ")

    def test_values(self) -> None:
        result = run_text("insert app\ninsert apple\ncontains app\n")
        text = render_stats(result)
        self.assertIn("size                  2\n", text)
        self.assertIn("peakSize              2\n", text)
        self.assertIn("nodes                 6\n", text)
        self.assertIn("peakNodes             6\n", text)
        self.assertIn("height                5\n", text)
        self.assertIn("operations            3\n", text)
        self.assertIn("inserts               2\n", text)
        self.assertIn("duplicates            0\n", text)
        self.assertIn("deletes               0\n", text)
        self.assertIn("prunedNodes           0\n", text)
        self.assertIn("lookups               1\n", text)
        self.assertIn("builds                0\n", text)
        self.assertIn("charsVisited          11\n", text)
        self.assertIn("words                 [app, apple]\n", text)

    def test_stats_empty_script(self) -> None:
        text = render_stats(run_text(""))
        self.assertIn("size                  0\n", text)
        self.assertIn("nodes                 1\n", text)
        self.assertIn("peakNodes             1\n", text)
        self.assertIn("height                0\n", text)
        self.assertIn("words                 []\n", text)

    def test_stats_words_with_unicode(self) -> None:
        text = render_stats(run_text("insert 👋\ninsert 안녕\ninsert a\n"))
        self.assertIn("words                 [a, 안녕, 👋]\n", text)


class JsonReportTests(unittest.TestCase):
    def test_valid_json_and_values(self) -> None:
        result = run_text("insert app\ninsert apple\ncontains app\ndelete apple\n")
        report = json.loads(render_json(result))
        self.assertEqual(report["size"], 1)
        self.assertEqual(report["peakSize"], 2)
        self.assertEqual(report["nodes"], 4)
        self.assertEqual(report["peakNodes"], 6)
        self.assertEqual(report["height"], 3)
        self.assertEqual(report["operations"], 4)
        self.assertEqual(report["inserts"], 2)
        self.assertEqual(report["duplicates"], 0)
        self.assertEqual(report["deletes"], 1)
        self.assertEqual(report["prunedNodes"], 2)
        self.assertEqual(report["lookups"], 1)
        self.assertEqual(report["builds"], 0)
        self.assertEqual(report["charsVisited"], 16)
        self.assertEqual(report["words"], ["app"])

    def test_json_ends_with_newline(self) -> None:
        text = render_json(run_text("insert a\n"))
        self.assertTrue(text.endswith("}\n"))

    def test_json_key_order(self) -> None:
        text = render_json(run_text(""))
        keys = [
            line.split(":")[0].strip().strip('"')
            for line in text.splitlines()
            if ":" in line
        ]
        self.assertEqual(
            keys,
            [
                "size",
                "peakSize",
                "nodes",
                "peakNodes",
                "height",
                "operations",
                "inserts",
                "duplicates",
                "deletes",
                "prunedNodes",
                "lookups",
                "builds",
                "charsVisited",
                "words",
            ],
        )

    def test_json_words_are_quoted_and_escaped(self) -> None:
        result = run_text('insert a"b\ninsert c\\d\ninsert a\x00b\n')
        report = json.loads(render_json(result))
        self.assertEqual(report["words"], ['a\x00b', 'a"b', "c\\d"])
        text = render_json(result)
        self.assertIn('"a\\"b"', text)
        self.assertIn('"c\\\\d"', text)
        self.assertIn('"a\\u0000b"', text)

    def test_json_non_ascii_readable(self) -> None:
        text = render_json(run_text("insert 안녕\n"))
        self.assertIn('"안녕"', text)
        self.assertNotIn("\\uc548", text)


if __name__ == "__main__":
    unittest.main()
