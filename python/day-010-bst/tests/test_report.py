"""Tests for the stats and JSON reports."""

from __future__ import annotations

import json
import unittest

from bstops.engine import execute
from bstops.report import KEY_WIDTH, json_quote, render_json, render_stats
from bstops.script import Source, parse_script


def run(lines, variant="plain"):
    return execute(parse_script(Source("s.bst", lines)), variant)


class StatsReportTests(unittest.TestCase):
    def test_key_width_is_twenty(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)

    def test_row_order_and_shape_plain(self) -> None:
        result = run(
            ["insert b 2", "insert a 1", "insert c 3", "search a", "delete b"], "plain"
        )
        text = render_stats(result)
        names = [line[:KEY_WIDTH].rstrip() for line in text.splitlines()]
        self.assertEqual(
            names,
            [
                "variant",
                "nodes",
                "peakNodes",
                "height",
                "leaves",
                "operations",
                "inserts",
                "overwrites",
                "deletes",
                "deletesLeaf",
                "deletesOneChild",
                "deletesTwoChildren",
                "lookups",
                "comparisons",
                "rotations",
                "ll",
                "rr",
                "lr",
                "rl",
                "keys",
            ],
        )
        self.assertTrue(text.endswith("\n"))

    def test_alignment_two_spaces_after_key_column(self) -> None:
        text = render_stats(run(["insert a 1"], "avl"))
        for line in text.splitlines():
            self.assertEqual(len(line) >= KEY_WIDTH + 2, True)
            self.assertEqual(line[KEY_WIDTH : KEY_WIDTH + 2], "  ")

    def test_plain_rotation_rows_are_dashes(self) -> None:
        text = render_stats(run(["insert c 3", "insert b 2", "insert a 1"], "plain"))
        for name in ("rotations", "ll", "rr", "lr", "rl"):
            line = next(l for l in text.splitlines() if l.startswith(name + " "))
            self.assertEqual(line[KEY_WIDTH:].strip(), "-")

    def test_avl_rotation_rows_are_numbers(self) -> None:
        result = run(["insert c 3", "insert b 2", "insert a 1"], "avl")
        text = render_stats(result)
        rows = {}
        for line in text.splitlines():
            rows[line[:KEY_WIDTH].strip()] = line[KEY_WIDTH:].strip()
        self.assertEqual(rows["variant"], "avl")
        self.assertEqual(rows["rotations"], "1")
        self.assertEqual(rows["ll"], "1")
        self.assertEqual(rows["rr"], "0")
        self.assertEqual(rows["lr"], "0")
        self.assertEqual(rows["rl"], "0")
        self.assertEqual(rows["keys"], "[a, b, c]")

    def test_stats_values_match_result(self) -> None:
        result = run(
            [
                "insert 30 c",
                "insert 20 b",
                "insert 10 a",
                "insert 40 d",
                "insert 50 e",
                "insert 20 B",
                "search 30",
                "delete 10",
                "between 20 50",
            ],
            "avl",
        )
        rows = {}
        for line in render_stats(result).splitlines():
            rows[line[:KEY_WIDTH].strip()] = line[KEY_WIDTH:].strip()
        self.assertEqual(rows["nodes"], str(result.nodes))
        self.assertEqual(rows["peakNodes"], str(result.peak_nodes))
        self.assertEqual(rows["height"], str(result.height))
        self.assertEqual(rows["leaves"], str(result.leaves))
        self.assertEqual(rows["operations"], str(result.operations))
        self.assertEqual(rows["inserts"], str(result.inserts))
        self.assertEqual(rows["overwrites"], "1")
        self.assertEqual(rows["deletes"], "1")
        self.assertEqual(rows["deletesLeaf"], "1")
        self.assertEqual(rows["deletesOneChild"], "0")
        self.assertEqual(rows["deletesTwoChildren"], "0")
        self.assertEqual(rows["lookups"], "1")
        self.assertEqual(rows["comparisons"], str(result.comparisons))
        self.assertEqual(rows["keys"], "[20, 30, 40, 50]")

    def test_empty_tree_report(self) -> None:
        text = render_stats(run([], "avl"))
        rows = {l[:KEY_WIDTH].strip(): l[KEY_WIDTH:].strip() for l in text.splitlines()}
        self.assertEqual(rows["nodes"], "0")
        self.assertEqual(rows["height"], "0")
        self.assertEqual(rows["leaves"], "0")
        self.assertEqual(rows["keys"], "[]")


class JsonReportTests(unittest.TestCase):
    def test_plain_json_structure(self) -> None:
        result = run(
            ["insert b 2", "insert a 1", "insert c 3", "search a", "delete b"], "plain"
        )
        data = json.loads(render_json(result))
        self.assertEqual(data["variant"], "plain")
        self.assertEqual(data["nodes"], 2)
        self.assertEqual(data["peakNodes"], 3)
        self.assertEqual(data["height"], 2)
        self.assertEqual(data["leaves"], 1)
        self.assertEqual(data["operations"], 5)
        self.assertEqual(data["inserts"], 3)
        self.assertEqual(data["overwrites"], 0)
        self.assertEqual(data["deletes"], 1)
        self.assertEqual(data["deletesLeaf"], 0)
        self.assertEqual(data["deletesOneChild"], 0)
        self.assertEqual(data["deletesTwoChildren"], 1)
        self.assertEqual(data["lookups"], 1)
        self.assertEqual(data["keys"], ["a", "c"])
        for name in ("rotations", "ll", "rr", "lr", "rl"):
            self.assertIsNone(data[name])

    def test_avl_json_rotation_numbers(self) -> None:
        result = run(["insert c 3", "insert b 2", "insert a 1"], "avl")
        data = json.loads(render_json(result))
        self.assertEqual(data["variant"], "avl")
        self.assertEqual(data["rotations"], 1)
        self.assertEqual(data["ll"], 1)
        self.assertEqual(data["rr"], 0)
        self.assertEqual(data["lr"], 0)
        self.assertEqual(data["rl"], 0)

    def test_json_ends_with_newline_and_is_pretty_printed(self) -> None:
        text = render_json(run(["insert a 1"]))
        self.assertTrue(text.endswith("}\n"))
        self.assertTrue(text.startswith("{\n"))
        self.assertIn('\n  "variant": "plain",\n', text)

    def test_keys_array_is_one_line(self) -> None:
        text = render_json(run(["insert b 2", "insert a 1", "insert 👋 3"]))
        line = next(l for l in text.splitlines() if l.strip().startswith('"keys"'))
        self.assertEqual(line, '  "keys": ["a", "b", "👋"]')

    def test_empty_keys_one_line(self) -> None:
        text = render_json(run([]))
        self.assertIn('  "keys": []\n', text)

    def test_non_ascii_stays_readable(self) -> None:
        text = render_json(run(["insert 안녕 세상"]))
        self.assertIn('"안녕"', text)
        self.assertNotIn("\\uc548", text)

    def test_json_quote_escapes(self) -> None:
        self.assertEqual(json_quote("plain"), '"plain"')
        self.assertEqual(json_quote('a"b'), '"a\\"b"')
        self.assertEqual(json_quote("a\\b"), '"a\\\\b"')
        self.assertEqual(json_quote("a\nb\tc\r"), '"a\\nb\\tc\\r"')
        self.assertEqual(json_quote("\b\f"), '"\\b\\f"')
        self.assertEqual(json_quote("\x00\x01\x1f"), '"\\u0000\\u0001\\u001f"')
        self.assertEqual(json_quote("안녕👋"), '"안녕👋"')

    def test_json_round_trips_special_keys(self) -> None:
        result = run(["insert a\"b v1", "insert c\\d v2", "insert e\x01f v3", "insert 한글 값"])
        data = json.loads(render_json(result))
        self.assertEqual(sorted(data["keys"]), sorted(["a\"b", "c\\d", "e\x01f", "한글"]))

    def test_json_field_order(self) -> None:
        text = render_json(run([], "avl"))
        positions = [
            text.index(f'  "{name}"')
            for name in (
                "variant",
                "nodes",
                "peakNodes",
                "height",
                "leaves",
                "operations",
                "inserts",
                "overwrites",
                "deletes",
                "deletesLeaf",
                "deletesOneChild",
                "deletesTwoChildren",
                "lookups",
                "comparisons",
                "rotations",
                "ll",
                "rr",
                "lr",
                "rl",
                "keys",
            )
        ]
        self.assertEqual(positions, sorted(positions))


if __name__ == "__main__":
    unittest.main()
