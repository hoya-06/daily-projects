"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from knapops.engine import RunResult
from knapops.report import KEY_WIDTH, json_quote, render_json, render_stats


def sample_result(**overrides) -> RunResult:
    values = dict(
        items=3,
        peak_items=4,
        operations=9,
        adds=4,
        removes=1,
        solves=2,
        dp_cells=30,
        transitions=20,
        comparisons=14,
        last_capacity=5,
        last_value=7,
        last_weight=5,
        last_chosen=["a", "c"],
        output="[a, c] = 7 (weight=5/5)\n",
    )
    values.update(overrides)
    return RunResult(**values)


class JsonQuoteTests(unittest.TestCase):
    def test_plain(self) -> None:
        self.assertEqual(json_quote("abc"), '"abc"')

    def test_escapes(self) -> None:
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')
        self.assertEqual(json_quote("a\nb\rc\td"), '"a\\nb\\rc\\td"')
        self.assertEqual(json_quote("\b\f"), '"\\b\\f"')

    def test_control_character(self) -> None:
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')

    def test_non_ascii_kept_readable(self) -> None:
        self.assertEqual(json_quote("가👋"), '"가👋"')


class StatsReportTests(unittest.TestCase):
    def test_rows_and_padding(self) -> None:
        text = render_stats(sample_result())
        lines = text.splitlines()
        self.assertEqual(len(lines), 13)
        self.assertEqual(KEY_WIDTH, 20)
        for line in lines:
            self.assertEqual(line[KEY_WIDTH : KEY_WIDTH + 2], "  ")

    def test_values(self) -> None:
        lines = render_stats(sample_result()).splitlines()
        self.assertEqual(
            [line.split()[0] for line in lines],
            [
                "items",
                "peakItems",
                "operations",
                "adds",
                "removes",
                "solves",
                "dpCells",
                "transitions",
                "comparisons",
                "lastCapacity",
                "lastValue",
                "lastWeight",
                "lastChosen",
            ],
        )
        self.assertEqual(lines[9], "lastCapacity          5")
        self.assertEqual(lines[10], "lastValue             7")
        self.assertEqual(lines[11], "lastWeight            5")
        self.assertEqual(lines[12], "lastChosen            [a, c]")

    def test_absent_values_are_dashes(self) -> None:
        result = sample_result(
            last_capacity=None,
            last_value=None,
            last_weight=None,
            last_chosen=None,
        )
        lines = render_stats(result).splitlines()
        self.assertEqual(lines[9], "lastCapacity          -")
        self.assertEqual(lines[10], "lastValue             -")
        self.assertEqual(lines[11], "lastWeight            -")
        self.assertEqual(lines[12], "lastChosen            -")

    def test_empty_list_is_brackets(self) -> None:
        result = sample_result(
            last_capacity=0, last_value=0, last_weight=0, last_chosen=[]
        )
        lines = render_stats(result).splitlines()
        self.assertEqual(lines[9], "lastCapacity          0")
        self.assertEqual(lines[12], "lastChosen            []")


class JsonReportTests(unittest.TestCase):
    def test_valid_json_with_all_fields(self) -> None:
        text = render_json(sample_result())
        self.assertTrue(text.endswith("}\n"))
        data = json.loads(text)
        self.assertEqual(
            list(data.keys()),
            [
                "items",
                "peakItems",
                "operations",
                "adds",
                "removes",
                "solves",
                "dpCells",
                "transitions",
                "comparisons",
                "lastCapacity",
                "lastValue",
                "lastWeight",
                "lastChosen",
            ],
        )
        self.assertEqual(data["items"], 3)
        self.assertEqual(data["lastCapacity"], 5)
        self.assertEqual(data["lastValue"], 7)
        self.assertEqual(data["lastWeight"], 5)
        self.assertEqual(data["lastChosen"], ["a", "c"])

    def test_null_for_absent_values(self) -> None:
        result = sample_result(
            last_capacity=None,
            last_value=None,
            last_weight=None,
            last_chosen=None,
        )
        data = json.loads(render_json(result))
        self.assertIsNone(data["lastCapacity"])
        self.assertIsNone(data["lastValue"])
        self.assertIsNone(data["lastWeight"])
        self.assertIsNone(data["lastChosen"])

    def test_empty_list_stays_array(self) -> None:
        result = sample_result(
            last_capacity=0, last_value=0, last_weight=0, last_chosen=[]
        )
        text = render_json(result)
        data = json.loads(text)
        self.assertEqual(data["lastChosen"], [])
        self.assertIn('"lastChosen": []', text)

    def test_non_ascii_and_escapes_readable(self) -> None:
        result = sample_result(last_chosen=["안녕", 'a"b', "👋", "\ue000"])
        text = render_json(result)
        self.assertIn('"lastChosen": ["안녕", "a\\"b", "👋", "\ue000"]', text)
        json.loads(text)  # still valid JSON


if __name__ == "__main__":
    unittest.main()
