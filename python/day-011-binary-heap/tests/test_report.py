"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from heapops.engine import execute
from heapops.report import KEY_WIDTH, json_quote, render_json, render_stats
from heapops.script import Source, parse_script


def run(lines, variant="min"):
    return execute(parse_script(Source("s.heap", lines)), variant)


class StatsReportTests(unittest.TestCase):
    def test_key_width_is_twenty(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)

    def test_row_order_and_shape(self) -> None:
        result = run(["push b 2", "push a 1", "push c 3", "peek", "pop", "sort"])
        text = render_stats(result)
        names = [line[:KEY_WIDTH].rstrip() for line in text.splitlines()]
        self.assertEqual(
            names,
            [
                "variant",
                "size",
                "peakSize",
                "capacity",
                "operations",
                "pushes",
                "pops",
                "deletes",
                "builds",
                "sorts",
                "comparisons",
                "swaps",
                "siftUps",
                "siftDowns",
                "reallocations",
                "entries",
            ],
        )
        self.assertTrue(text.endswith("\n"))

    def test_alignment_two_spaces_after_key_column(self) -> None:
        text = render_stats(run(["push a 1"]))
        for line in text.splitlines():
            self.assertGreaterEqual(len(line), KEY_WIDTH + 2)
            self.assertEqual(line[KEY_WIDTH : KEY_WIDTH + 2], "  ")

    def test_stats_values_match_result(self) -> None:
        result = run(
            [
                "push 30 c",
                "push 20 b",
                "push 10 a",
                "pop",
                "delete 20",
                "build 5=e 1=a 3=c",
                "sort",
            ],
            "max",
        )
        rows = {line[:KEY_WIDTH].strip(): line[KEY_WIDTH:].strip() for line in render_stats(result).splitlines()}
        self.assertEqual(rows["variant"], "max")
        self.assertEqual(rows["size"], str(result.size))
        self.assertEqual(rows["peakSize"], str(result.peak_size))
        self.assertEqual(rows["capacity"], str(result.capacity))
        self.assertEqual(rows["operations"], "7")
        self.assertEqual(rows["pushes"], "3")
        self.assertEqual(rows["pops"], "1")
        self.assertEqual(rows["deletes"], "1")
        self.assertEqual(rows["builds"], "1")
        self.assertEqual(rows["sorts"], "1")
        self.assertEqual(rows["comparisons"], str(result.comparisons))
        self.assertEqual(rows["swaps"], str(result.swaps))
        self.assertEqual(rows["siftUps"], str(result.sift_ups))
        self.assertEqual(rows["siftDowns"], str(result.sift_downs))
        self.assertEqual(rows["reallocations"], str(result.reallocations))
        self.assertEqual(rows["entries"], "[5=e, 1=a, 3=c]")

    def test_empty_heap_report(self) -> None:
        text = render_stats(run([]))
        rows = {line[:KEY_WIDTH].strip(): line[KEY_WIDTH:].strip() for line in text.splitlines()}
        self.assertEqual(rows["size"], "0")
        self.assertEqual(rows["capacity"], "0")
        self.assertEqual(rows["peakSize"], "0")
        self.assertEqual(rows["entries"], "[]")

    def test_entries_use_equals_and_comma_format(self) -> None:
        text = render_stats(run(["push a=b c", "push a d=e"]))
        rows = {line[:KEY_WIDTH].strip(): line[KEY_WIDTH:].strip() for line in text.splitlines()}
        self.assertEqual(rows["entries"], "[a=d=e, a=b=c]")

    def test_stats_entries_keep_nul_key(self) -> None:
        text = render_stats(run(["push a\x00b v"]))
        row = next(line for line in text.splitlines() if line.startswith("entries"))
        self.assertEqual(row[:KEY_WIDTH].strip(), "entries")
        self.assertEqual(row[KEY_WIDTH + 2 :], "[a\x00b=v]")

    def test_variant_min_and_max(self) -> None:
        min_text = render_stats(run(["push a 1"], "min"))
        max_text = render_stats(run(["push a 1"], "max"))
        self.assertIn("variant               min\n", min_text)
        self.assertIn("variant               max\n", max_text)


class JsonReportTests(unittest.TestCase):
    def test_json_is_valid_and_has_all_fields(self) -> None:
        result = run(["push b 2", "push a 1", "peek", "pop", "sort"], "max")
        document = json.loads(render_json(result))
        self.assertEqual(
            list(document.keys()),
            [
                "variant",
                "size",
                "peakSize",
                "capacity",
                "operations",
                "pushes",
                "pops",
                "deletes",
                "builds",
                "sorts",
                "comparisons",
                "swaps",
                "siftUps",
                "siftDowns",
                "reallocations",
                "entries",
            ],
        )
        self.assertEqual(document["variant"], "max")
        self.assertEqual(document["size"], 1)
        self.assertEqual(document["peakSize"], 2)
        self.assertEqual(document["operations"], 5)
        self.assertEqual(document["pushes"], 2)
        self.assertEqual(document["pops"], 1)
        self.assertEqual(document["sorts"], 1)
        self.assertEqual(document["entries"], [{"key": "a", "value": "1"}])

    def test_json_ends_with_newline(self) -> None:
        text = render_json(run([]))
        self.assertTrue(text.startswith("{\n"))
        self.assertTrue(text.endswith("}\n"))

    def test_entries_empty_array(self) -> None:
        document = json.loads(render_json(run([])))
        self.assertEqual(document["entries"], [])

    def test_unicode_kept_readable(self) -> None:
        text = render_json(run(["push 안녕 세상", "push 👋 반가워"]))
        self.assertIn('{"key": "안녕", "value": "세상"}', text)
        self.assertIn('{"key": "👋", "value": "반가워"}', text)
        document = json.loads(text)
        self.assertEqual(len(document["entries"]), 2)

    def test_json_escapes_mandatory_characters(self) -> None:
        result = run(['push a"b c\\d'])
        text = render_json(result)
        self.assertIn('"key": "a\\"b"', text)
        self.assertIn('"value": "c\\\\d"', text)
        document = json.loads(text)
        self.assertEqual(document["entries"][0]["key"], 'a"b')
        self.assertEqual(document["entries"][0]["value"], "c\\d")

    def test_json_control_characters_escaped(self) -> None:
        self.assertEqual(json_quote("\x00"), '"\\u0000"')
        self.assertEqual(json_quote("\x1f"), '"\\u001f"')
        self.assertEqual(json_quote("\n\r\t\b\f"), '"\\n\\r\\t\\b\\f"')
        self.assertEqual(json_quote("a"), '"a"')

    def test_json_nul_key_roundtrips(self) -> None:
        document = json.loads(render_json(run(["push a\x00b v"])))
        self.assertEqual(document["entries"][0]["key"], "a\x00b")


if __name__ == "__main__":
    unittest.main()
