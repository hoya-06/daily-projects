"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from dagops.engine import RunResult
from dagops.report import KEY_WIDTH, json_quote, render_json, render_stats


def sample_result(**overrides) -> RunResult:
    values = dict(
        vertices=3,
        peak_vertices=4,
        edges=2,
        peak_edges=3,
        operations=9,
        adds=4,
        topo_runs=1,
        schedule_runs=1,
        critical_runs=1,
        heap_pushes=5,
        heap_pops=5,
        comparisons=3,
        edges_examined=12,
        last_duration=7,
        last_order=["a", "b", "c"],
        last_critical_path=["a", "c"],
        output="a\n",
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
        self.assertEqual(len(lines), 16)
        self.assertEqual(KEY_WIDTH, 20)
        for line in lines:
            self.assertEqual(line[KEY_WIDTH : KEY_WIDTH + 2], "  ")

    def test_values(self) -> None:
        lines = render_stats(sample_result()).splitlines()
        self.assertEqual(
            [line.split()[0] for line in lines],
            [
                "vertices",
                "peakVertices",
                "edges",
                "peakEdges",
                "operations",
                "adds",
                "topoRuns",
                "scheduleRuns",
                "criticalRuns",
                "heapPushes",
                "heapPops",
                "comparisons",
                "edgesExamined",
                "lastDuration",
                "lastOrder",
                "lastCriticalPath",
            ],
        )
        self.assertEqual(lines[13], "lastDuration          7")
        self.assertEqual(lines[14], "lastOrder             [a, b, c]")
        self.assertEqual(lines[15], "lastCriticalPath      [a, c]")

    def test_absent_values_are_dashes(self) -> None:
        result = sample_result(
            last_duration=None, last_order=None, last_critical_path=None
        )
        lines = render_stats(result).splitlines()
        self.assertEqual(lines[13], "lastDuration          -")
        self.assertEqual(lines[14], "lastOrder             -")
        self.assertEqual(lines[15], "lastCriticalPath      -")

    def test_empty_lists_are_brackets(self) -> None:
        result = sample_result(last_order=[], last_critical_path=[])
        lines = render_stats(result).splitlines()
        self.assertEqual(lines[14], "lastOrder             []")
        self.assertEqual(lines[15], "lastCriticalPath      []")


class JsonReportTests(unittest.TestCase):
    def test_valid_json_with_all_fields(self) -> None:
        text = render_json(sample_result())
        self.assertTrue(text.endswith("}\n"))
        data = json.loads(text)
        self.assertEqual(
            list(data.keys()),
            [
                "vertices",
                "peakVertices",
                "edges",
                "peakEdges",
                "operations",
                "adds",
                "topoRuns",
                "scheduleRuns",
                "criticalRuns",
                "heapPushes",
                "heapPops",
                "comparisons",
                "edgesExamined",
                "lastDuration",
                "lastOrder",
                "lastCriticalPath",
            ],
        )
        self.assertEqual(data["vertices"], 3)
        self.assertEqual(data["lastDuration"], 7)
        self.assertEqual(data["lastOrder"], ["a", "b", "c"])
        self.assertEqual(data["lastCriticalPath"], ["a", "c"])

    def test_null_for_absent_values(self) -> None:
        result = sample_result(
            last_duration=None, last_order=None, last_critical_path=None
        )
        data = json.loads(render_json(result))
        self.assertIsNone(data["lastDuration"])
        self.assertIsNone(data["lastOrder"])
        self.assertIsNone(data["lastCriticalPath"])

    def test_empty_lists_stay_arrays(self) -> None:
        result = sample_result(last_order=[], last_critical_path=[])
        text = render_json(result)
        data = json.loads(text)
        self.assertEqual(data["lastOrder"], [])
        self.assertEqual(data["lastCriticalPath"], [])
        self.assertIn('"lastCriticalPath": []', text)

    def test_non_ascii_and_escapes_readable(self) -> None:
        result = sample_result(
            last_order=["안녕", 'a"b', "👋"],
            last_critical_path=["\ue000", "\U0001f44b"],
        )
        text = render_json(result)
        self.assertIn('"lastOrder": ["안녕", "a\\"b", "👋"]', text)
        self.assertIn('"lastCriticalPath": ["\ue000", "\U0001f44b"]', text)
        json.loads(text)  # still valid JSON
