"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from graphops.engine import RunResult, execute
from graphops.report import KEY_WIDTH, json_quote, render_json, render_stats
from graphops.script import Source, parse_script


def result_from(script: str, variant: str = "undirected") -> RunResult:
    return execute(parse_script(Source("t", script.splitlines())), variant)


class JsonQuoteTests(unittest.TestCase):
    def test_plain_text(self) -> None:
        self.assertEqual(json_quote("abc"), '"abc"')

    def test_quotes_and_backslashes(self) -> None:
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')

    def test_control_characters(self) -> None:
        self.assertEqual(
            json_quote("\n\r\t\b\f\x01\x1f"),
            '"\\n\\r\\t\\b\\f\\u0001\\u001f"',
        )

    def test_nul_is_escaped(self) -> None:
        self.assertEqual(json_quote("a\x00b"), '"a\\u0000b"')

    def test_non_ascii_stays_readable(self) -> None:
        self.assertEqual(json_quote("안녕 👋"), '"안녕 👋"')

    def test_round_trip_through_json_module(self) -> None:
        for text in ('a"b', "back\\slash", "줄\n바꿈", "tab\there", "👋\ue000", "nul\x00x"):
            self.assertEqual(json.loads(json_quote(text)), text)


class StatsReportTests(unittest.TestCase):
    def test_row_order_and_padding(self) -> None:
        result = result_from("addEdge b a 2\naddVertex c\nvertices\nbfs a\n")
        stats = render_stats(result)
        expected = (
            f"{'variant':<{KEY_WIDTH}}  undirected\n"
            f"{'vertices':<{KEY_WIDTH}}  3\n"
            f"{'peakVertices':<{KEY_WIDTH}}  3\n"
            f"{'edges':<{KEY_WIDTH}}  1\n"
            f"{'peakEdges':<{KEY_WIDTH}}  1\n"
            f"{'operations':<{KEY_WIDTH}}  4\n"
            f"{'adds':<{KEY_WIDTH}}  2\n"
            f"{'removes':<{KEY_WIDTH}}  0\n"
            f"{'lookups':<{KEY_WIDTH}}  1\n"
            f"{'traversals':<{KEY_WIDTH}}  1\n"
            f"{'dijkstraRuns':<{KEY_WIDTH}}  0\n"
            f"{'relaxations':<{KEY_WIDTH}}  0\n"
            f"{'heapPushes':<{KEY_WIDTH}}  0\n"
            f"{'heapPops':<{KEY_WIDTH}}  0\n"
            f"{'vertexNames':<{KEY_WIDTH}}  [a, b, c]\n"
        )
        self.assertEqual(stats, expected)

    def test_every_row_ends_with_newline(self) -> None:
        stats = render_stats(result_from(""))
        self.assertEqual(stats.count("\n"), 15)
        self.assertTrue(stats.endswith("vertexNames           []\n"))

    def test_directed_variant_row(self) -> None:
        stats = render_stats(result_from("", "directed"))
        self.assertIn("variant               directed\n", stats)


class JsonReportTests(unittest.TestCase):
    def test_key_order_and_values(self) -> None:
        result = result_from("addEdge a b 3\nshortestPath a b\n")
        report = render_json(result)
        expected = "\n".join(
            [
                "{",
                '  "variant": "undirected",',
                '  "vertices": 2,',
                '  "peakVertices": 2,',
                '  "edges": 1,',
                '  "peakEdges": 1,',
                '  "operations": 2,',
                '  "adds": 1,',
                '  "removes": 0,',
                '  "lookups": 0,',
                '  "traversals": 0,',
                '  "dijkstraRuns": 1,',
                '  "relaxations": 2,',
                '  "heapPushes": 2,',
                '  "heapPops": 2,',
                '  "vertexNames": ["a", "b"]',
                "}",
                "",
            ]
        )
        self.assertEqual(report, expected)

    def test_json_round_trip(self) -> None:
        result = result_from('addEdge a b 1\naddEdge 안녕 "q" 2\nvertices\n')
        parsed = json.loads(render_json(result))
        self.assertEqual(parsed["variant"], "undirected")
        self.assertEqual(parsed["vertexNames"], ['"q"', "a", "b", "안녕"])
        self.assertEqual(list(parsed.keys()), [
            "variant",
            "vertices",
            "peakVertices",
            "edges",
            "peakEdges",
            "operations",
            "adds",
            "removes",
            "lookups",
            "traversals",
            "dijkstraRuns",
            "relaxations",
            "heapPushes",
            "heapPops",
            "vertexNames",
        ])

    def test_empty_json_report(self) -> None:
        report = render_json(result_from("", "directed"))
        parsed = json.loads(report)
        self.assertEqual(parsed["variant"], "directed")
        self.assertEqual(parsed["vertexNames"], [])
        self.assertTrue(report.endswith("}\n"))

    def test_non_ascii_names_stay_readable(self) -> None:
        report = render_json(result_from("addVertex 안녕\naddVertex 👋\n"))
        self.assertIn('"vertexNames": ["안녕", "👋"]', report)

    def test_control_characters_in_json_names(self) -> None:
        report = render_json(result_from("addVertex a\x01b\n"))
        parsed = json.loads(report)
        self.assertEqual(parsed["vertexNames"], ["a\x01b"])
        self.assertIn("a\\u0001b", report)


if __name__ == "__main__":
    unittest.main()
