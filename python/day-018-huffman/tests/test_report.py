"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from huffops.engine import RunResult
from huffops.report import KEY_WIDTH, json_quote, render_json, render_stats


def sample_result(**overrides):
    fields = dict(
        operations=5,
        builds=1,
        heap_pushes=9,
        heap_pops=8,
        comparisons=17,
        merges=4,
        encodes=1,
        decodes=1,
        encoded_bits=23,
        decoded_chars=11,
        symbol_count=5,
        tree_nodes=9,
        last_code_length=23,
        output="",
    )
    fields.update(overrides)
    return RunResult(**fields)


class StatsTests(unittest.TestCase):
    def test_key_width(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)

    def test_exact_stats_output(self) -> None:
        expected = (
            "operations            5\n"
            "builds                1\n"
            "heapPushes            9\n"
            "heapPops              8\n"
            "comparisons           17\n"
            "merges                4\n"
            "encodes               1\n"
            "decodes               1\n"
            "encodedBits           23\n"
            "decodedChars          11\n"
            "symbolCount           5\n"
            "treeNodes             9\n"
            "lastCodeLength        23\n"
        )
        self.assertEqual(render_stats(sample_result()), expected)

    def test_dash_before_first_encode(self) -> None:
        text = render_stats(sample_result(last_code_length=None))
        self.assertTrue(text.endswith("lastCodeLength        -\n"))

    def test_all_rows_have_22_column_value_start(self) -> None:
        for line in render_stats(sample_result()).splitlines():
            self.assertEqual(len(line), 22 + len(line[22:]))
            self.assertEqual(line[20:22], "  ")
            key = line[:20].rstrip(" ")
            self.assertLessEqual(len(key), 20)


class JsonTests(unittest.TestCase):
    def test_json_parses_and_matches(self) -> None:
        data = json.loads(render_json(sample_result()))
        self.assertEqual(
            data,
            {
                "operations": 5,
                "builds": 1,
                "heapPushes": 9,
                "heapPops": 8,
                "comparisons": 17,
                "merges": 4,
                "encodes": 1,
                "decodes": 1,
                "encodedBits": 23,
                "decodedChars": 11,
                "symbolCount": 5,
                "treeNodes": 9,
                "lastCodeLength": 23,
            },
        )

    def test_json_null_and_exact_text(self) -> None:
        text = render_json(sample_result(last_code_length=None))
        self.assertEqual(
            text,
            "{\n"
            '  "operations": 5,\n'
            '  "builds": 1,\n'
            '  "heapPushes": 9,\n'
            '  "heapPops": 8,\n'
            '  "comparisons": 17,\n'
            '  "merges": 4,\n'
            '  "encodes": 1,\n'
            '  "decodes": 1,\n'
            '  "encodedBits": 23,\n'
            '  "decodedChars": 11,\n'
            '  "symbolCount": 5,\n'
            '  "treeNodes": 9,\n'
            '  "lastCodeLength": null\n'
            "}\n",
        )

    def test_key_order(self) -> None:
        keys = list(json.loads(render_json(sample_result())).keys())
        self.assertEqual(
            keys,
            [
                "operations",
                "builds",
                "heapPushes",
                "heapPops",
                "comparisons",
                "merges",
                "encodes",
                "decodes",
                "encodedBits",
                "decodedChars",
                "symbolCount",
                "treeNodes",
                "lastCodeLength",
            ],
        )

    def test_json_quote(self) -> None:
        self.assertEqual(json_quote("abc"), '"abc"')
        self.assertEqual(json_quote("가👋"), '"가👋"')
        self.assertEqual(json_quote('a"b'), '"a\\"b"')
        self.assertEqual(json_quote("a\\b"), '"a\\\\b"')
        self.assertEqual(json_quote("\n\r\t\b\f"), '"\\n\\r\\t\\b\\f"')
        self.assertEqual(json_quote("\x00\x1f"), '"\\u0000\\u001f"')


if __name__ == "__main__":
    unittest.main()
