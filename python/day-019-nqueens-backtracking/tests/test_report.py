"""Tests for the --stats and --json reports."""

from __future__ import annotations

import json
import unittest

from nqueensops.engine import RunResult
from nqueensops.report import KEY_WIDTH, render_json, render_stats


def make_result(**overrides) -> RunResult:
    values = dict(
        operations=7,
        solves=2,
        counts=1,
        lists=1,
        nodes_visited=15720,
        placements=2056,
        backtracks=1964,
        constraint_checks=24648,
        solutions_found=95,
        board_size=8,
        fixed_queens=0,
        last_solution=[0, 4, 7, 5, 2, 6, 1, 3],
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
                "lists",
                "nodesVisited",
                "placements",
                "backtracks",
                "constraintChecks",
                "solutionsFound",
                "boardSize",
                "fixedQueens",
                "lastSolution",
            ],
        )
        for line in lines:
            self.assertEqual(line[20:22], "  ")
            self.assertNotIn(" ", line[:20].rstrip())
        self.assertEqual(lines[0], "operations            7")
        self.assertEqual(lines[2], "counts                1")
        self.assertEqual(lines[4], "nodesVisited          15720")
        self.assertEqual(lines[7], "constraintChecks      24648")
        self.assertEqual(lines[9], "boardSize             8")
        self.assertEqual(lines[11], "lastSolution          [0, 4, 7, 5, 2, 6, 1, 3]")

    def test_stats_last_solution_dash_when_absent(self) -> None:
        text = render_stats(make_result(last_solution=None, solves=0))
        self.assertTrue(text.endswith("lastSolution          -\n"))

    def test_stats_fixed_queens(self) -> None:
        text = render_stats(make_result(fixed_queens=3))
        self.assertIn("fixedQueens           3\n", text)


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
                "lists",
                "nodesVisited",
                "placements",
                "backtracks",
                "constraintChecks",
                "solutionsFound",
                "boardSize",
                "fixedQueens",
                "lastSolution",
            ],
        )
        self.assertEqual(data["solutionsFound"], 95)
        self.assertEqual(data["lastSolution"], [0, 4, 7, 5, 2, 6, 1, 3])
        self.assertEqual(data["boardSize"], 8)

    def test_json_null_last_solution(self) -> None:
        data = json.loads(render_json(make_result(last_solution=None)))
        self.assertIsNone(data["lastSolution"])
        self.assertIn('"lastSolution": null\n', render_json(make_result(last_solution=None)))

    def test_json_exact_layout(self) -> None:
        text = render_json(make_result(last_solution=[1, 3, 0, 2], operations=1, solves=1))
        self.assertEqual(
            text,
            "{\n"
            '  "operations": 1,\n'
            '  "solves": 1,\n'
            '  "counts": 1,\n'
            '  "lists": 1,\n'
            '  "nodesVisited": 15720,\n'
            '  "placements": 2056,\n'
            '  "backtracks": 1964,\n'
            '  "constraintChecks": 24648,\n'
            '  "solutionsFound": 95,\n'
            '  "boardSize": 8,\n'
            '  "fixedQueens": 0,\n'
            '  "lastSolution": [1, 3, 0, 2]\n'
            "}\n",
        )


if __name__ == "__main__":
    unittest.main()
