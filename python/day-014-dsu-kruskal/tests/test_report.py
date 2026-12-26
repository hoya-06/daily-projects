"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from dsuops.engine import RunResult
from dsuops.report import KEY_WIDTH, json_quote, render_json, render_stats


def sample_result(**overrides) -> RunResult:
    values = dict(
        vertices=3,
        peak_vertices=4,
        edges=2,
        component_count=1,
        operations=9,
        adds=3,
        unions=1,
        noops=1,
        finds=6,
        find_steps=4,
        path_compressions=1,
        mst_runs=1,
        sorts=1,
        comparisons=2,
        edges_examined=2,
        edges_accepted=2,
        last_mst_weight=7,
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
        self.assertEqual(len(lines), 17)
        self.assertEqual(KEY_WIDTH, 20)
        for line in lines:
            self.assertEqual(line[KEY_WIDTH : KEY_WIDTH + 2], "  ")
            self.assertEqual(line[KEY_WIDTH - 1] != " " or len(line.split("  ")[0]) < KEY_WIDTH, True)
        self.assertEqual(lines[0], "vertices              3")
        self.assertEqual(lines[1], "peakVertices          4")
        self.assertEqual(lines[2], "edges                 2")
        self.assertEqual(lines[3], "componentCount        1")
        self.assertEqual(lines[9], "findSteps             4")
        self.assertEqual(lines[10], "pathCompressions      1")
        self.assertEqual(lines[16], "lastMstWeight         7")
        self.assertTrue(text.endswith("\n"))

    def test_last_mst_weight_dash_when_none(self) -> None:
        text = render_stats(sample_result(last_mst_weight=None))
        self.assertEqual(text.splitlines()[-1], "lastMstWeight         -")

    def test_stats_keys_in_order(self) -> None:
        keys = [line[:KEY_WIDTH].strip() for line in render_stats(sample_result()).splitlines()]
        self.assertEqual(
            keys,
            [
                "vertices",
                "peakVertices",
                "edges",
                "componentCount",
                "operations",
                "adds",
                "unions",
                "noops",
                "finds",
                "findSteps",
                "pathCompressions",
                "mstRuns",
                "sorts",
                "comparisons",
                "edgesExamined",
                "edgesAccepted",
                "lastMstWeight",
            ],
        )


class JsonReportTests(unittest.TestCase):
    def test_valid_json_and_values(self) -> None:
        text = render_json(sample_result())
        self.assertTrue(text.endswith("}\n"))
        data = json.loads(text)
        self.assertEqual(data["vertices"], 3)
        self.assertEqual(data["peakVertices"], 4)
        self.assertEqual(data["componentCount"], 1)
        self.assertEqual(data["findSteps"], 4)
        self.assertEqual(data["pathCompressions"], 1)
        self.assertEqual(data["lastMstWeight"], 7)
        self.assertEqual(len(data), 17)

    def test_null_last_weight(self) -> None:
        data = json.loads(render_json(sample_result(last_mst_weight=None)))
        self.assertIsNone(data["lastMstWeight"])
        text = render_json(sample_result(last_mst_weight=None))
        self.assertIn('  "lastMstWeight": null\n', text)

    def test_key_order(self) -> None:
        text = render_json(sample_result())
        keys = [line.split('"')[1] for line in text.splitlines() if '"' in line]
        self.assertEqual(
            keys,
            [
                "vertices",
                "peakVertices",
                "edges",
                "componentCount",
                "operations",
                "adds",
                "unions",
                "noops",
                "finds",
                "findSteps",
                "pathCompressions",
                "mstRuns",
                "sorts",
                "comparisons",
                "edgesExamined",
                "edgesAccepted",
                "lastMstWeight",
            ],
        )

    def test_zero_values(self) -> None:
        result = sample_result(
            vertices=0, peak_vertices=0, edges=0, component_count=0, operations=0,
            adds=0, unions=0, noops=0, finds=0, find_steps=0, path_compressions=0,
            mst_runs=0, sorts=0, comparisons=0, edges_examined=0, edges_accepted=0,
            last_mst_weight=None, output="",
        )
        data = json.loads(render_json(result))
        self.assertTrue(all(value in (0, None) for value in data.values()))


if __name__ == "__main__":
    unittest.main()
