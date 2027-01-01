"""Tests for the --stats and --json reports."""

from __future__ import annotations

import json
import unittest

from sudokuops.engine import RunResult
from sudokuops.report import KEY_WIDTH, render_json, render_stats

SOLVED = "534678912672195348198342567859761423426853791713924856961537284287419635345286179"


def make_result(**overrides) -> RunResult:
    values = dict(
        operations=5,
        solves=1,
        counts=1,
        nodes_visited=41679,
        placements=4631,
        backtracks=4630,
        constraint_checks=60707,
        solutions_found=2,
        given_count=30,
        empty_cells=51,
        last_solution=SOLVED,
        output="",
    )
    values.update(overrides)
    return RunResult(**values)


class StatsTests(unittest.TestCase):
    def test_key_width(self) -> None:
        self.assertEqual(KEY_WIDTH, 20)

    def test_stats_rows_and_padding(self) -> None:
        text = render_stats(make_result())
        lines = text.splitlines()
        self.assertEqual(
            [line.split("  ")[0].rstrip() for line in lines],
            [
                "operations",
                "solves",
                "counts",
                "nodesVisited",
                "placements",
                "backtracks",
                "constraintChecks",
                "solutionsFound",
                "givenCount",
                "emptyCells",
                "lastSolution",
            ],
        )
        for line in lines:
            self.assertEqual(line[20:22], "  ")
            self.assertNotIn(" ", line[:20].rstrip())
        self.assertEqual(lines[0], "operations            5")
        self.assertEqual(lines[1], "solves                1")
        self.assertEqual(lines[2], "counts                1")
        self.assertEqual(lines[3], "nodesVisited          41679")
        self.assertEqual(lines[6], "constraintChecks      60707")
        self.assertEqual(lines[8], "givenCount            30")
        self.assertEqual(lines[9], "emptyCells            51")
        self.assertEqual(lines[10], "lastSolution          " + SOLVED)

    def test_stats_last_solution_dash_when_absent(self) -> None:
        text = render_stats(make_result(last_solution=None, solves=0))
        self.assertTrue(text.endswith("lastSolution          -\n"))

    def test_stats_longest_key_padding(self) -> None:
        text = render_stats(make_result())
        for line in text.splitlines():
            self.assertGreaterEqual(len(line), 22)

    def test_stats_ends_with_newline(self) -> None:
        self.assertTrue(render_stats(make_result()).endswith("\n"))


class JsonTests(unittest.TestCase):
    def test_json_parses_and_matches_fields(self) -> None:
        text = render_json(make_result())
        self.assertTrue(text.endswith("}\n"))
        data = json.loads(text)
        self.assertEqual(
            list(data.keys()),
            [
                "operations",
                "solves",
                "counts",
                "nodesVisited",
                "placements",
                "backtracks",
                "constraintChecks",
                "solutionsFound",
                "givenCount",
                "emptyCells",
                "lastSolution",
            ],
        )
        self.assertEqual(data["operations"], 5)
        self.assertEqual(data["nodesVisited"], 41679)
        self.assertEqual(data["givenCount"], 30)
        self.assertEqual(data["emptyCells"], 51)
        self.assertEqual(data["lastSolution"], SOLVED)

    def test_json_null_last_solution(self) -> None:
        text = render_json(make_result(last_solution=None))
        data = json.loads(text)
        self.assertIsNone(data["lastSolution"])
        self.assertIn('  "lastSolution": null\n', text)

    def test_json_layout(self) -> None:
        text = render_json(make_result())
        lines = text.splitlines()
        self.assertEqual(lines[0], "{")
        self.assertEqual(lines[-1], "}")
        self.assertEqual(lines[1], '  "operations": 5,')
        self.assertEqual(lines[-2], '  "lastSolution": "' + SOLVED + '"')


if __name__ == "__main__":
    unittest.main()
