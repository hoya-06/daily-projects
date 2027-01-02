"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from intervalops.engine import execute
from intervalops.report import KEY_WIDTH, render_json, render_stats
from intervalops.script import Source, parse_script


def run_text(text: str):
    return execute(parse_script(Source("s.iv", text.splitlines())))


class ReportTests(unittest.TestCase):
    def test_fresh_stats(self) -> None:
        result = run_text("")
        self.assertEqual(
            render_stats(result),
            "operations            0\n"
            "adds                  0\n"
            "removes               0\n"
            "sorts                 0\n"
            "comparisons           0\n"
            "schedules             0\n"
            "weighteds             0\n"
            "merges                0\n"
            "intervalCount         0\n"
            "peakIntervals         0\n"
            "lastScheduleCount     -\n"
            "lastWeightedValue     -\n",
        )

    def test_fresh_json(self) -> None:
        result = run_text("")
        self.assertEqual(
            render_json(result),
            "{\n"
            '  "operations": 0,\n'
            '  "adds": 0,\n'
            '  "removes": 0,\n'
            '  "sorts": 0,\n'
            '  "comparisons": 0,\n'
            '  "schedules": 0,\n'
            '  "weighteds": 0,\n'
            '  "merges": 0,\n'
            '  "intervalCount": 0,\n'
            '  "peakIntervals": 0,\n'
            '  "lastScheduleCount": null,\n'
            '  "lastWeightedValue": null\n'
            "}\n",
        )

    def test_stats_after_commands(self) -> None:
        result = run_text("add a 1 4 2\nadd b 3 5 3\nschedule\nweighted\nmerge\n")
        text = render_stats(result)
        self.assertIn("operations            5\n", text)
        self.assertIn("adds                  2\n", text)
        self.assertIn("sorts                 3\n", text)
        self.assertIn("schedules             1\n", text)
        self.assertIn("weighteds             1\n", text)
        self.assertIn("merges                1\n", text)
        self.assertIn("intervalCount         2\n", text)
        self.assertIn("peakIntervals         2\n", text)
        self.assertIn("lastScheduleCount     1\n", text)
        self.assertIn("lastWeightedValue     3\n", text)

    def test_key_width(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)
        result = run_text("")
        for line in render_stats(result).splitlines():
            self.assertEqual(line[20:22], "  ")
            self.assertNotEqual(line[22:].strip(), "")
            self.assertEqual(line[22:], line[22:].strip())

    def test_json_is_valid_and_matches_fields(self) -> None:
        result = run_text("add a 1 4 2\nadd b 3 5 3\nschedule\nweighted\nmerge\n")
        data = json.loads(render_json(result))
        self.assertEqual(
            data,
            {
                "operations": 5,
                "adds": 2,
                "removes": 0,
                "sorts": 3,
                "comparisons": data["comparisons"],
                "schedules": 1,
                "weighteds": 1,
                "merges": 1,
                "intervalCount": 2,
                "peakIntervals": 2,
                "lastScheduleCount": 1,
                "lastWeightedValue": 3,
            },
        )
        self.assertGreater(data["comparisons"], 0)
        self.assertEqual(list(data.keys()), [
            "operations", "adds", "removes", "sorts", "comparisons",
            "schedules", "weighteds", "merges", "intervalCount",
            "peakIntervals", "lastScheduleCount", "lastWeightedValue",
        ])

    def test_json_null_after_add(self) -> None:
        result = run_text("add a 1 4\nschedule\nadd b 4 6\n")
        data = json.loads(render_json(result))
        self.assertIsNone(data["lastScheduleCount"])
        self.assertIsNone(data["lastWeightedValue"])
        self.assertEqual(data["schedules"], 1)

    def test_reports_end_with_newline(self) -> None:
        result = run_text("add a 1 4\nweighted\n")
        self.assertTrue(render_stats(result).endswith("\n"))
        self.assertTrue(render_json(result).endswith("}\n"))


if __name__ == "__main__":
    unittest.main()
