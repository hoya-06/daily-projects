"""Tests for the stats and JSON report renderers."""

from __future__ import annotations

import unittest

from editops.engine import RunResult, execute
from editops.report import KEY_WIDTH, json_quote, render_json, render_stats
from editops.script import Source, parse_script


def run_text(text: str) -> RunResult:
    return execute(parse_script(Source("<test>", text.split("\n"))))


EMPTY_RESULT = RunResult(
    operations=0,
    runs=0,
    dp_cells=0,
    comparisons=0,
    matches=0,
    substitutions=0,
    deletions=0,
    insertions=0,
    last_distance=None,
    len_a=0,
    len_b=0,
    output="",
)


class StatsTests(unittest.TestCase):
    def test_empty_stats(self) -> None:
        self.assertEqual(
            render_stats(EMPTY_RESULT),
            "operations            0\n"
            "runs                  0\n"
            "dpCells               0\n"
            "comparisons           0\n"
            "matches               0\n"
            "substitutions         0\n"
            "deletions             0\n"
            "insertions            0\n"
            "lastDistance          -\n"
            "lenA                  0\n"
            "lenB                  0\n",
        )

    def test_key_width(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)

    def test_stats_after_run(self) -> None:
        result = run_text("setA kitten\nsetB sitting\ndistance\n")
        self.assertEqual(
            render_stats(result),
            "operations            3\n"
            "runs                  1\n"
            "dpCells               56\n"
            "comparisons           42\n"
            "matches               4\n"
            "substitutions         2\n"
            "deletions             0\n"
            "insertions            1\n"
            "lastDistance          3\n"
            "lenA                  6\n"
            "lenB                  7\n",
        )

    def test_every_row_has_padded_key_and_two_spaces(self) -> None:
        result = run_text("setA ab\nsetB a\ndistance\n")
        lines = render_stats(result).splitlines()
        self.assertEqual(len(lines), 11)
        for line in lines:
            self.assertEqual(len(line[:20]), 20)
            self.assertEqual(line[20:22], "  ")
            self.assertTrue(line[:20].strip())
            self.assertEqual(line[:20].rstrip(), line[:20].strip())
            self.assertTrue(line[22:])

    def test_large_values(self) -> None:
        result = run_text("setA abc\nsetB \ncosts 1 1000000000 1\ndistance\n")
        stats = render_stats(result)
        self.assertIn(f"{'lastDistance':<20}  3000000000\n", stats)


class JsonTests(unittest.TestCase):
    def test_empty_json(self) -> None:
        self.assertEqual(
            render_json(EMPTY_RESULT),
            "{\n"
            '  "operations": 0,\n'
            '  "runs": 0,\n'
            '  "dpCells": 0,\n'
            '  "comparisons": 0,\n'
            '  "matches": 0,\n'
            '  "substitutions": 0,\n'
            '  "deletions": 0,\n'
            '  "insertions": 0,\n'
            '  "lastDistance": null,\n'
            '  "lenA": 0,\n'
            '  "lenB": 0\n'
            "}\n",
        )

    def test_json_after_run(self) -> None:
        result = run_text("setA kitten\nsetB sitting\ndistance\n")
        self.assertEqual(
            render_json(result),
            "{\n"
            '  "operations": 3,\n'
            '  "runs": 1,\n'
            '  "dpCells": 56,\n'
            '  "comparisons": 42,\n'
            '  "matches": 4,\n'
            '  "substitutions": 2,\n'
            '  "deletions": 0,\n'
            '  "insertions": 1,\n'
            '  "lastDistance": 3,\n'
            '  "lenA": 6,\n'
            '  "lenB": 7\n'
            "}\n",
        )

    def test_json_after_clear_has_null_last_distance(self) -> None:
        result = run_text("setA ab\nsetB a\ndistance\nclear\n")
        self.assertIn('  "lastDistance": null,\n', render_json(result))
        self.assertIn('  "runs": 1,\n', render_json(result))

    def test_json_is_valid_json(self) -> None:
        import json

        result = run_text("setA 안녕\nsetB 안녕히\nalign\ndump\n")
        parsed = json.loads(render_json(result))
        self.assertEqual(
            list(parsed.keys()),
            [
                "operations",
                "runs",
                "dpCells",
                "comparisons",
                "matches",
                "substitutions",
                "deletions",
                "insertions",
                "lastDistance",
                "lenA",
                "lenB",
            ],
        )
        self.assertEqual(parsed["lastDistance"], 1)
        self.assertEqual((parsed["lenA"], parsed["lenB"]), (2, 3))

    def test_json_quote_escapes(self) -> None:
        self.assertEqual(json_quote('a"b'), '"a\\"b"')
        self.assertEqual(json_quote("a\\b"), '"a\\\\b"')
        self.assertEqual(json_quote("\n\r\t\b\f"), '"\\n\\r\\t\\b\\f"')
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')
        self.assertEqual(json_quote("안녕👋"), '"안녕👋"')
        self.assertEqual(json_quote("\ue000"), '"\ue000"')

    def test_render_json_with_unicode_names_in_output_irrelevant(self) -> None:
        # Reports contain numbers only; quotes still cover any text.
        self.assertEqual(json_quote(""), '""')


if __name__ == "__main__":
    unittest.main()
