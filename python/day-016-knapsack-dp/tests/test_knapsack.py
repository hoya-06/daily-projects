"""Tests for the item catalog, the full 2-D DP table, reconstruction and limits."""

from __future__ import annotations

import random
import unittest
from typing import List, Sequence, Tuple

from knapops.errors import KnapError
from knapops.knapsack import (
    MAX_CAPACITY,
    MAX_CELLS,
    MAX_TABLE_CELLS,
    MAX_VALUE,
    Knapsack,
    format_item,
    format_names,
)


def brute_best(items: Sequence[Tuple[str, int, int]], count: int, capacity: int) -> int:
    """Best value over the first *count* items by enumerating all subsets."""
    best = 0
    for mask in range(1 << count):
        weight = 0
        value = 0
        for index in range(count):
            if mask & (1 << index):
                weight += items[index][1]
                value += items[index][2]
        if weight <= capacity and value > best:
            best = value
    return best


def brute_prefer_skip(
    items: Sequence[Tuple[str, int, int]], capacity: int
) -> Tuple[List[str], int, int]:
    """Optimal subset chosen with the prefer-skip tie-break, by brute force."""
    count = len(items)
    remaining = capacity
    value = brute_best(items, count, capacity)
    chosen: List[str] = []
    i = count
    while i > 0:
        if brute_best(items, i - 1, remaining) == value:
            i -= 1
        else:
            name, weight, item_value = items[i - 1]
            chosen.append(name)
            remaining -= weight
            value -= item_value
            i -= 1
    chosen.reverse()
    return chosen, capacity - remaining, brute_best(items, count, capacity)


class CatalogTests(unittest.TestCase):
    def test_starts_empty(self) -> None:
        catalog = Knapsack()
        self.assertEqual(catalog.item_count, 0)
        self.assertTrue(catalog.query_empty())
        self.assertEqual(catalog.query_items(), "[]")
        self.assertEqual(catalog.query_size(), 0)
        self.assertEqual(catalog.dump_lines(), [])

    def test_add_keeps_code_point_order(self) -> None:
        catalog = Knapsack()
        for name in ["banana", "apple", "cherry"]:
            catalog.add(name, 1, 2)
        self.assertEqual([item.name for item in catalog.items], ["apple", "banana", "cherry"])
        self.assertEqual(
            catalog.query_items(),
            "[apple(w=1, v=2), banana(w=1, v=2), cherry(w=1, v=2)]",
        )
        self.assertEqual(catalog.query_size(), 3)
        self.assertFalse(catalog.query_empty())
        self.assertEqual(catalog.adds, 3)

    def test_code_point_order_emoji_above_private_use(self) -> None:
        catalog = Knapsack()
        catalog.add("\U0001f44b", 1, 1)  # U+1F44B
        catalog.add("\ue000", 2, 2)  # U+E000
        catalog.add("a", 3, 3)
        self.assertEqual([item.name for item in catalog.items], ["a", "\ue000", "\U0001f44b"])
        self.assertEqual(
            catalog.dump_lines(),
            ["1: a (w=3, v=3)", "2: \ue000 (w=2, v=2)", "3: \U0001f44b (w=1, v=1)"],
        )

    def test_korean_and_control_names(self) -> None:
        catalog = Knapsack()
        catalog.add("사과", 2, 5)
        catalog.add("가", 1, 1)
        self.assertEqual([item.name for item in catalog.items], ["가", "사과"])
        self.assertEqual(catalog.query_items(), "[가(w=1, v=1), 사과(w=2, v=5)]")

    def test_name_with_embedded_nul(self) -> None:
        catalog = Knapsack()
        catalog.add("a\0b", 1, 2)
        catalog.add("a", 1, 1)
        self.assertEqual([item.name for item in catalog.items], ["a", "a\0b"])
        self.assertEqual(catalog.query_items(), "[a(w=1, v=1), a\0b(w=1, v=2)]")

    def test_duplicate_add_is_error(self) -> None:
        catalog = Knapsack()
        catalog.add("apple", 2, 3)
        with self.assertRaises(KnapError) as caught:
            catalog.add("apple", 1, 1)
        self.assertEqual(str(caught.exception), "item 'apple' already exists.")
        self.assertEqual(catalog.adds, 1)
        self.assertEqual(catalog.item_count, 1)

    def test_remove_item(self) -> None:
        catalog = Knapsack()
        catalog.add("apple", 2, 3)
        catalog.add("banana", 3, 4)
        catalog.remove("apple")
        self.assertEqual([item.name for item in catalog.items], ["banana"])
        self.assertEqual(catalog.removes, 1)

    def test_remove_missing_is_error(self) -> None:
        catalog = Knapsack()
        with self.assertRaises(KnapError) as caught:
            catalog.remove("ghost")
        self.assertEqual(str(caught.exception), "item 'ghost' does not exist.")
        self.assertEqual(catalog.removes, 0)

    def test_clear_keeps_counters_and_resets_last(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 2, 3)
        catalog.add("b", 3, 4)
        catalog.solve(4)
        catalog.remove("b")
        catalog.clear()
        self.assertEqual(catalog.item_count, 0)
        self.assertIsNone(catalog.last_capacity)
        self.assertIsNone(catalog.last_value)
        self.assertIsNone(catalog.last_weight)
        self.assertIsNone(catalog.last_chosen)
        self.assertEqual(catalog.adds, 2)
        self.assertEqual(catalog.removes, 1)
        self.assertEqual(catalog.solves, 1)

    def test_format_helpers(self) -> None:
        catalog = Knapsack()
        catalog.add("x", 0, 0)
        self.assertEqual(format_item(catalog.items[0]), "x(w=0, v=0)")
        self.assertEqual(format_names([]), "[]")
        self.assertEqual(format_names(["x", "y"]), "[x, y]")


class SolveTests(unittest.TestCase):
    def test_classic_example(self) -> None:
        result = Knapsack()
        result.add("a", 2, 3)
        result.add("b", 3, 4)
        result.add("c", 4, 5)
        result.add("d", 5, 8)
        self.assertEqual(result.solve(5), "[d] = 8 (weight=5/5)")
        self.assertEqual(result.last_capacity, 5)
        self.assertEqual(result.last_value, 8)
        self.assertEqual(result.last_weight, 5)
        self.assertEqual(result.last_chosen, ["d"])
        # Capacity 6: a + c = 8 ties d = 8; prefer-skip keeps a + c.
        self.assertEqual(result.solve(6), "[a, c] = 8 (weight=6/6)")
        # Capacity 7: a + d = 11 (weight 7) beats b + c = 9.
        self.assertEqual(result.solve(7), "[a, d] = 11 (weight=7/7)")

    def test_empty_catalog(self) -> None:
        catalog = Knapsack()
        self.assertEqual(catalog.solve(0), "[] = 0 (weight=0/0)")
        self.assertEqual(catalog.solve(10), "[] = 0 (weight=0/10)")
        self.assertEqual(catalog.last_chosen, [])
        self.assertEqual(catalog.last_capacity, 10)
        self.assertEqual(catalog.dp_cells, 1 + 11)
        self.assertEqual(catalog.transitions, 0)
        self.assertEqual(catalog.comparisons, 0)

    def test_zero_capacity(self) -> None:
        catalog = Knapsack()
        catalog.add("heavy", 1, 100)
        self.assertEqual(catalog.solve(0), "[] = 0 (weight=0/0)")
        catalog.add("feather", 0, 7)
        self.assertEqual(catalog.solve(0), "[feather] = 7 (weight=0/0)")

    def test_zero_weight_items(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 0, 3)
        catalog.add("b", 0, 4)
        catalog.add("c", 0, 0)
        catalog.add("d", 1, 100)
        self.assertEqual(catalog.solve(1), "[a, b, d] = 107 (weight=1/1)")

    def test_zero_value_items_never_taken(self) -> None:
        catalog = Knapsack()
        catalog.add("empty", 1, 0)
        catalog.add("a", 1, 2)
        self.assertEqual(catalog.solve(1), "[a] = 2 (weight=1/1)")
        # Zero-value items never raise the optimum, so prefer-skip skips them.
        self.assertEqual(catalog.solve(2), "[a] = 2 (weight=1/2)")

    def test_prefer_skip_tie_break(self) -> None:
        # a and b have identical weight and value: skipping b keeps a.
        catalog = Knapsack()
        catalog.add("a", 2, 3)
        catalog.add("b", 2, 3)
        self.assertEqual(catalog.solve(2), "[a] = 3 (weight=2/2)")

    def test_prefer_skip_keeps_earlier_items(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 1, 2)
        catalog.add("m", 2, 4)
        catalog.add("z", 1, 2)
        # [a, z] = 4 vs [m] = 4: prefer-skip skips z (equal to top over a,m? no:
        # dp[3][2] = 4 = dp[2][2] ([m])) so [m] is kept.
        self.assertEqual(catalog.solve(2), "[m] = 4 (weight=2/2)")

    def test_heavy_item_ignored(self) -> None:
        catalog = Knapsack()
        catalog.add("tiny", 1, 1)
        catalog.add("huge", 1000, 9999)
        self.assertEqual(catalog.solve(5), "[tiny] = 1 (weight=1/5)")

    def test_unicode_names_in_result(self) -> None:
        catalog = Knapsack()
        catalog.add("사과", 2, 5)
        catalog.add("배", 3, 7)
        self.assertEqual(catalog.solve(3), "[배] = 7 (weight=3/3)")
        catalog.add("\U0001f44b", 1, 1)
        self.assertEqual(catalog.solve(3), "[배] = 7 (weight=3/3)")
        self.assertEqual(catalog.solve(4), "[배, \U0001f44b] = 8 (weight=4/4)")

    def test_counters_accumulate_across_solves(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 2, 3)  # W=4: comparisons = 4-2+1 = 3
        catalog.add("b", 1, 2)  # W=4: comparisons = 4-1+1 = 4
        catalog.solve(4)
        self.assertEqual(catalog.solves, 1)
        self.assertEqual(catalog.dp_cells, 3 * 5)
        self.assertEqual(catalog.transitions, 2 * 5)
        self.assertEqual(catalog.comparisons, 7)
        catalog.add("c", 10, 1)  # heavier than capacity: 0 comparisons
        catalog.solve(4)
        self.assertEqual(catalog.solves, 2)
        self.assertEqual(catalog.dp_cells, 3 * 5 + 4 * 5)
        self.assertEqual(catalog.transitions, 2 * 5 + 3 * 5)
        self.assertEqual(catalog.comparisons, 7 + 7)

    def test_table_counts_as_solve(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 2, 3)
        lines = catalog.table(3)
        self.assertEqual(catalog.solves, 1)
        self.assertEqual(catalog.last_capacity, 3)
        self.assertEqual(catalog.last_value, 3)
        self.assertEqual(catalog.last_weight, 2)
        self.assertEqual(catalog.last_chosen, ["a"])
        self.assertEqual(lines, ["0: 0 0 0 0", "1(a): 0 0 3 3"])

    def test_value_overflow_is_reported(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 1, MAX_VALUE)
        catalog.add("b", 1, 1)
        # Row 1 is fine; row 2 overflows at capacity 2 when b takes on top of a.
        with self.assertRaises(KnapError) as caught:
            catalog.solve(2)
        self.assertEqual(
            str(caught.exception),
            f"value overflow on item 'b' at capacity 2.",
        )

    def test_value_overflow_at_exact_boundary_does_not_happen(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 1, MAX_VALUE - 1)
        catalog.add("b", 1, 1)
        self.assertEqual(catalog.solve(2), "[a, b] = 9223372036854775807 (weight=2/2)")

    def test_overflow_increments_no_solver_counter(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 1, MAX_VALUE)
        catalog.add("b", 1, 1)
        with self.assertRaises(KnapError):
            catalog.solve(2)
        self.assertEqual(catalog.solves, 0)
        self.assertEqual(catalog.dp_cells, 0)
        self.assertEqual(catalog.transitions, 0)
        self.assertEqual(catalog.comparisons, 0)

    def test_cell_cap_exceeded(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 1, 1)
        # 2 rows x 2000001 cols = 4000002 cells > 4000000
        with self.assertRaises(KnapError) as caught:
            catalog.solve(2000000 // 2 * 2)
        # capacity is bounded by the parser, but the solver takes any int64;
        # check a table over the cap using capacity 2000000 would be 4000002.
        self.assertIn("exceeding the 4000000-cell limit.", str(caught.exception))
        self.assertEqual(catalog.solves, 0)

    def test_cell_cap_exact_boundary_allowed(self) -> None:
        catalog = Knapsack()
        for index in range(3):  # 4 rows
            catalog.add(f"i{index}", 10, 1)
        # 4 rows x 1000000 cols = 4000000 cells exactly, allowed (heavy items).
        result = catalog.solve(999999)
        self.assertEqual(result, "[i0, i1, i2] = 3 (weight=30/999999)")
        self.assertEqual(catalog.dp_cells, MAX_CELLS)

    def test_cell_cap_message_uses_rows_cols_cells(self) -> None:
        catalog = Knapsack()
        for index in range(4):  # 5 rows
            catalog.add(f"i{index}", 10, 1)
        with self.assertRaises(KnapError) as caught:
            catalog.solve(1000000)
        self.assertEqual(
            str(caught.exception),
            "DP table needs 5 x 1000001 = 5000005 cells, exceeding the 4000000-cell limit.",
        )

    def test_table_output_limit(self) -> None:
        catalog = Knapsack()
        for index in range(10):  # 11 rows
            catalog.add(f"i{index}", 1, 1)
        # 11 rows x 183 cols = 2013 cells > 2000, under the 4M DP cap.
        with self.assertRaises(KnapError) as caught:
            catalog.table(182)
        self.assertEqual(
            str(caught.exception),
            "table output is limited to 2000 cells (this table needs 2013).",
        )
        self.assertEqual(catalog.solves, 0)

    def test_table_output_exact_limit(self) -> None:
        catalog = Knapsack()
        for index in range(9):  # 10 rows
            catalog.add(f"i{index}", 1, 1)
        # 10 rows x 200 cols = 2000 cells exactly: allowed.
        lines = catalog.table(199)
        self.assertEqual(len(lines), 10)
        self.assertEqual(catalog.solves, 1)
        self.assertEqual(catalog.last_value, 9)

    def test_table_dp_cap_is_checked_before_output_limit(self) -> None:
        catalog = Knapsack()
        catalog.add("a", 1, 1)  # 2 rows
        with self.assertRaises(KnapError) as caught:
            catalog.table(1000000)  # 2 x 1000001 = 2000002 cells: over output limit
        self.assertEqual(
            str(caught.exception),
            "table output is limited to 2000 cells (this table needs 2000002).",
        )

    def test_table_rows_format(self) -> None:
        catalog = Knapsack()
        catalog.add("apple", 2, 3)
        catalog.add("banana", 3, 4)
        catalog.add("cherry", 4, 5)
        lines = catalog.table(4)
        self.assertEqual(
            lines,
            [
                "0: 0 0 0 0 0",
                "1(apple): 0 0 3 3 3",
                "2(banana): 0 0 3 4 4",
                "3(cherry): 0 0 3 4 5",
            ],
        )

    def test_table_empty_catalog(self) -> None:
        catalog = Knapsack()
        self.assertEqual(catalog.table(3), ["0: 0 0 0 0"])
        self.assertEqual(catalog.table(0), ["0: 0"])

    def test_table_with_zero_weight_item(self) -> None:
        catalog = Knapsack()
        catalog.add("feather", 0, 7)
        catalog.add("rock", 2, 5)
        self.assertEqual(
            catalog.table(3),
            [
                "0: 0 0 0 0",
                "1(feather): 7 7 7 7",
                "2(rock): 7 7 12 12",
            ],
        )

    def test_capacity_bound_constant(self) -> None:
        self.assertEqual(MAX_CAPACITY, 1000000)
        self.assertEqual(MAX_TABLE_CELLS, 2000)


class RandomizedBruteForceTests(unittest.TestCase):
    def test_random_instances_match_brute_force(self) -> None:
        rng = random.Random(20261228)
        for case in range(80):
            count = rng.randint(0, 7)
            capacity = rng.randint(0, 14)
            triples: List[Tuple[str, int, int]] = []
            catalog = Knapsack()
            for index in range(count):
                name = f"i{index}"
                weight = rng.randint(0, 6)
                value = rng.randint(0, 9)
                triples.append((name, weight, value))
                catalog.add(name, weight, value)
            # catalog order is i0 < i1 < ... < i9 in code-point order
            expected_names, expected_weight, expected_value = brute_prefer_skip(
                triples, capacity
            )
            line = catalog.solve(capacity)
            expected_line = (
                f"{format_names(expected_names)} = {expected_value} "
                f"(weight={expected_weight}/{capacity})"
            )
            self.assertEqual(line, expected_line, f"case {case}")
            self.assertEqual(catalog.last_value, expected_value)
            self.assertEqual(catalog.last_weight, expected_weight)
            self.assertEqual(catalog.last_chosen, expected_names)

    def test_random_instances_fill_counts(self) -> None:
        rng = random.Random(16016)
        for _ in range(40):
            count = rng.randint(0, 6)
            capacity = rng.randint(0, 10)
            catalog = Knapsack()
            weights: List[int] = []
            for index in range(count):
                weight = rng.randint(0, 5)
                weights.append(weight)
                catalog.add(f"x{index}", weight, rng.randint(0, 5))
            catalog.solve(capacity)
            self.assertEqual(catalog.dp_cells, (count + 1) * (capacity + 1))
            self.assertEqual(catalog.transitions, count * (capacity + 1))
            expected_comparisons = sum(
                max(0, capacity - weight + 1) for weight in weights
            )
            self.assertEqual(catalog.comparisons, expected_comparisons)

    def test_random_tables_match_reference_dp(self) -> None:
        rng = random.Random(4242)
        for case in range(30):
            count = rng.randint(0, 5)
            capacity = rng.randint(0, 8)
            triples: List[Tuple[str, int, int]] = []
            catalog = Knapsack()
            for index in range(count):
                name = f"i{index}"
                weight = rng.randint(0, 5)
                value = rng.randint(0, 9)
                triples.append((name, weight, value))
                catalog.add(name, weight, value)
            # Reference table via recursive definition memoised by hand.
            table = [[0] * (capacity + 1) for _ in range(count + 1)]
            for i in range(1, count + 1):
                _, weight, value = triples[i - 1]
                for c in range(capacity + 1):
                    skip = table[i - 1][c]
                    take = (
                        table[i - 1][c - weight] + value if weight <= c else -1
                    )
                    table[i][c] = max(skip, take)
            lines = catalog.table(capacity)
            expected: List[str] = []
            for i in range(count + 1):
                label = "0" if i == 0 else f"{i}({triples[i - 1][0]})"
                expected.append(label + ": " + " ".join(str(v) for v in table[i]))
            self.assertEqual(lines, expected, f"case {case}")
            self.assertEqual(catalog.last_value, table[count][capacity])


if __name__ == "__main__":
    unittest.main()
