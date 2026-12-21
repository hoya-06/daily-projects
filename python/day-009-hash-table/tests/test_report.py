"""Tests for the exact bytes of the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from hashops.engine import execute
from hashops.report import json_quote, render_json, render_stats
from hashops.script import Source, parse_script


def run(lines, strategy="probing", capacity=None):
    return execute(parse_script(Source("s.ht", lines)), strategy, capacity)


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
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')

    def test_named_escapes(self) -> None:
        self.assertEqual(json_quote("\n\r\t\b\f"), '"\\n\\r\\t\\b\\f"')


class StatsReportTests(unittest.TestCase):
    def test_empty_chaining_table(self) -> None:
        report = render_stats(run([], "chaining"))
        self.assertEqual(
            report,
            "strategy        chaining\n"
            "capacity        8\n"
            "size            0\n"
            "peakSize        0\n"
            "loadFactor      0.000\n"
            "operations      0\n"
            "puts            0\n"
            "overwrites      0\n"
            "deletes         0\n"
            "lookups         0\n"
            "resizes         0\n"
            "collisions      0\n"
            "probes          0\n"
            "maxChain        0\n"
            "maxProbe        -\n"
            "tombstones      -\n"
            "bucketsUsed     0\n"
            "entries         []\n",
        )

    def test_empty_probing_table(self) -> None:
        report = render_stats(run([], "probing"))
        self.assertEqual(
            report,
            "strategy        probing\n"
            "capacity        8\n"
            "size            0\n"
            "peakSize        0\n"
            "loadFactor      0.000\n"
            "operations      0\n"
            "puts            0\n"
            "overwrites      0\n"
            "deletes         0\n"
            "lookups         0\n"
            "resizes         0\n"
            "collisions      0\n"
            "probes          0\n"
            "maxChain        -\n"
            "maxProbe        0\n"
            "tombstones      0\n"
            "bucketsUsed     0\n"
            "entries         []\n",
        )

    def test_chaining_rows_exact(self) -> None:
        result = run(
            ["put a 1", "put 👋 2", "put a 3", "get 👋", "delete 👋", "keys"],
            "chaining",
            4,
        )
        report = render_stats(result)
        self.assertEqual(
            report,
            "strategy        chaining\n"
            "capacity        4\n"
            "size            1\n"
            "peakSize        2\n"
            "loadFactor      0.250\n"
            "operations      6\n"
            "puts            3\n"
            "overwrites      1\n"
            "deletes         1\n"
            "lookups         1\n"
            "resizes         0\n"
            "collisions      1\n"
            "probes          5\n"
            "maxChain        2\n"
            "maxProbe        -\n"
            "tombstones      -\n"
            "bucketsUsed     1\n"
            "entries         [a=3]\n",
        )

    def test_probing_rows_exact(self) -> None:
        result = run(
            ["put a 1", "put 👋 2", "delete a", "put c 3"],
            "probing",
            4,
        )
        report = render_stats(result)
        self.assertEqual(
            report,
            "strategy        probing\n"
            "capacity        4\n"
            "size            2\n"
            "peakSize        2\n"
            "loadFactor      0.500\n"
            "operations      4\n"
            "puts            3\n"
            "overwrites      0\n"
            "deletes         1\n"
            "lookups         0\n"
            "resizes         0\n"
            "collisions      1\n"
            "probes          5\n"
            "maxChain        -\n"
            "maxProbe        2\n"
            "tombstones      1\n"
            "bucketsUsed     2\n"
            "entries         [c=3, 👋=2]\n",
        )

    def test_key_column_is_padded_to_14(self) -> None:
        report = render_stats(run([]))
        for line in report.splitlines():
            self.assertEqual(line[14:16], "  ")

    def test_entries_keep_non_ascii(self) -> None:
        result = run(["put 안녕 세상", "put a 1"], "chaining")
        self.assertIn("entries         [a=1, 안녕=세상]\n", render_stats(result))


class JsonReportTests(unittest.TestCase):
    def test_empty_table_json_exact(self) -> None:
        report = render_json(run([], "probing"))
        self.assertEqual(
            report,
            "{\n"
            '  "strategy": "probing",\n'
            '  "capacity": 8,\n'
            '  "size": 0,\n'
            '  "peakSize": 0,\n'
            '  "loadFactor": 0.000,\n'
            '  "operations": 0,\n'
            '  "puts": 0,\n'
            '  "overwrites": 0,\n'
            '  "deletes": 0,\n'
            '  "lookups": 0,\n'
            '  "resizes": 0,\n'
            '  "collisions": 0,\n'
            '  "probes": 0,\n'
            '  "maxChain": null,\n'
            '  "maxProbe": 0,\n'
            '  "tombstones": 0,\n'
            '  "bucketsUsed": 0,\n'
            '  "entries": []\n'
            "}\n",
        )

    def test_entries_json_exact(self) -> None:
        result = run(["put a 1", "put 👋 2"], "chaining")
        report = render_json(result)
        self.assertEqual(
            report,
            "{\n"
            '  "strategy": "chaining",\n'
            '  "capacity": 8,\n'
            '  "size": 2,\n'
            '  "peakSize": 2,\n'
            '  "loadFactor": 0.250,\n'
            '  "operations": 2,\n'
            '  "puts": 2,\n'
            '  "overwrites": 0,\n'
            '  "deletes": 0,\n'
            '  "lookups": 0,\n'
            '  "resizes": 0,\n'
            '  "collisions": 0,\n'
            '  "probes": 0,\n'
            '  "maxChain": 1,\n'
            '  "maxProbe": null,\n'
            '  "tombstones": null,\n'
            '  "bucketsUsed": 2,\n'
            '  "entries": [\n'
            '    {"key": "a", "value": "1"},\n'
            '    {"key": "👋", "value": "2"}\n'
            "  ]\n"
            "}\n",
        )

    def test_json_parses_and_matches_result(self) -> None:
        result = run(
            ["put a 1", "put b 2", "delete b", "has b", "put 안녕 세상"],
            "probing",
            4,
        )
        parsed = json.loads(render_json(result))
        self.assertEqual(parsed["strategy"], "probing")
        self.assertEqual(parsed["capacity"], 4)
        self.assertEqual(parsed["size"], result.size)
        self.assertEqual(parsed["peakSize"], result.peak_size)
        self.assertEqual(parsed["loadFactor"], result.load_thousandths / 1000)
        self.assertEqual(parsed["operations"], result.operations)
        self.assertEqual(parsed["puts"], result.puts)
        self.assertEqual(parsed["overwrites"], result.overwrites)
        self.assertEqual(parsed["deletes"], result.deletes)
        self.assertEqual(parsed["lookups"], result.lookups)
        self.assertEqual(parsed["resizes"], result.resizes)
        self.assertEqual(parsed["collisions"], result.collisions)
        self.assertEqual(parsed["probes"], result.probes)
        self.assertIsNone(parsed["maxChain"])
        self.assertEqual(parsed["maxProbe"], result.max_probe)
        self.assertEqual(parsed["tombstones"], result.tombstones)
        self.assertEqual(parsed["bucketsUsed"], result.buckets_used)
        self.assertEqual(
            parsed["entries"],
            [{"key": key, "value": value} for key, value in result.entries],
        )

    def test_json_escapes_quotes_and_backslashes(self) -> None:
        result = run(["put k a\"b\\c"], "chaining")
        report = render_json(result)
        self.assertIn('"value": "a\\"b\\\\c"', report)
        parsed = json.loads(report)
        self.assertEqual(parsed["entries"][0]["value"], 'a"b\\c')

    def test_json_control_characters_escaped(self) -> None:
        result = run(["put k \x01"], "chaining")
        report = render_json(result)
        self.assertIn('"value": "\\u0001"', report)


if __name__ == "__main__":
    unittest.main()
