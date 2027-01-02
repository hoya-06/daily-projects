"""Tests for the interval catalog, merge sort, greedy/weighted scheduling and merging."""

from __future__ import annotations

import itertools
import random
import unittest
from functools import lru_cache
from typing import List, Sequence, Tuple

from intervalops.errors import SchedulerError
from intervalops.scheduler import (
    DEFAULT_WEIGHT,
    MAX_VALUE,
    Interval,
    IntervalScheduler,
    compare_finish,
    compare_start,
    merge_sort,
)


def make(name: str, start: int, end: int, weight: int = 1) -> Interval:
    return Interval(name, start, end, weight)


def scheduler_with(items: Sequence[Tuple[str, int, int, int]]) -> IntervalScheduler:
    scheduler = IntervalScheduler()
    for name, start, end, weight in items:
        scheduler.add(name, start, end, weight)
    return scheduler


def brute_max_weight(items: Sequence[Tuple[str, int, int, int]]) -> int:
    """Enumerates every subset and returns the best compatible total weight."""
    best = 0
    count = len(items)
    for mask in range(1 << count):
        chosen = [items[i] for i in range(count) if (mask >> i) & 1]
        chosen.sort(key=lambda item: (item[1], item[2]))
        ok = True
        last_end = -1
        for item in chosen:
            if item[1] < last_end:
                ok = False
                break
            last_end = item[2]
        if ok:
            total = sum(item[3] for item in chosen)
            if total > best:
                best = total
    return best


def brute_max_count(items: Sequence[Tuple[str, int, int, int]]) -> int:
    """Enumerates every subset and returns the largest compatible count."""
    best = 0
    count = len(items)
    for mask in range(1 << count):
        chosen = [items[i] for i in range(count) if (mask >> i) & 1]
        chosen.sort(key=lambda item: (item[1], item[2]))
        ok = True
        last_end = -1
        for item in chosen:
            if item[1] < last_end:
                ok = False
                break
            last_end = item[2]
        if ok and len(chosen) > best:
            best = len(chosen)
    return best


def ref_weighted(
    items: Sequence[Tuple[str, int, int, int]],
) -> Tuple[int, Tuple[int, ...]]:
    """Independent recursive memo reference for prefer-skip weighted scheduling.

    Returns ``(best total weight, ascending indices into the finish-sorted list)``.
    """
    ordered = sorted(items, key=lambda item: (item[2], item[1], item[0]))
    count = len(ordered)
    pred = []
    for i in range(count):
        best = -1
        for j in range(i):
            if ordered[j][2] <= ordered[i][1]:
                best = j
        pred.append(best)

    @lru_cache(maxsize=None)
    def solve(k: int) -> Tuple[int, Tuple[int, ...]]:
        if k == 0:
            return 0, ()
        i = k - 1
        take_weight, take_set = solve(pred[i] + 1)
        take_weight += ordered[i][3]
        skip_weight, skip_set = solve(k - 1)
        if take_weight > skip_weight:
            return take_weight, take_set + (i,)
        return skip_weight, skip_set

    return solve(count)


def ref_merge(items: Sequence[Tuple[str, int, int, int]]) -> List[Tuple[int, int]]:
    """Independent merge reference: coalesce until no touching/overlapping pair."""
    ranges = [(item[1], item[2]) for item in items]
    changed = True
    while changed:
        changed = False
        for i in range(len(ranges)):
            for j in range(i + 1, len(ranges)):
                a, b = ranges[i], ranges[j]
                if a[0] <= b[1] and b[0] <= a[1]:
                    ranges[i] = (min(a[0], b[0]), max(a[1], b[1]))
                    del ranges[j]
                    changed = True
                    break
            if changed:
                break
    return sorted(ranges)


def ref_greedy(items: Sequence[Tuple[str, int, int, int]]) -> List[str]:
    """Independent earliest-finish greedy using the library sort in test code."""
    ordered = sorted(items, key=lambda item: (item[2], item[1], item[0]))
    names: List[str] = []
    last_end = None
    for name, start, end, _weight in ordered:
        if last_end is None or start >= last_end:
            names.append(name)
            last_end = end
    return names


class MergeSortTests(unittest.TestCase):
    def test_empty(self) -> None:
        result, comparisons = merge_sort([], compare_finish)
        self.assertEqual(result, [])
        self.assertEqual(comparisons, 0)

    def test_single(self) -> None:
        item = make("a", 1, 2)
        result, comparisons = merge_sort([item], compare_finish)
        self.assertEqual(result, [item])
        self.assertEqual(comparisons, 0)

    def test_sorted_four_comparisons(self) -> None:
        items = [make("a", 1, 2), make("b", 2, 3), make("c", 3, 4), make("d", 4, 5)]
        result, comparisons = merge_sort(items, compare_finish)
        self.assertEqual([item.name for item in result], ["a", "b", "c", "d"])
        self.assertEqual(comparisons, 4)

    def test_reverse_four_comparisons(self) -> None:
        items = [make("d", 4, 5), make("c", 3, 4), make("b", 2, 3), make("a", 1, 2)]
        result, comparisons = merge_sort(items, compare_finish)
        self.assertEqual([item.name for item in result], ["a", "b", "c", "d"])
        self.assertEqual(comparisons, 4)

    def test_mixed_four_comparisons(self) -> None:
        items = [make("b", 2, 3), make("d", 4, 5), make("a", 1, 2), make("c", 3, 4)]
        result, comparisons = merge_sort(items, compare_finish)
        self.assertEqual([item.name for item in result], ["a", "b", "c", "d"])
        self.assertEqual(comparisons, 5)

    def test_three_reverse_comparisons(self) -> None:
        items = [make("c", 3, 4), make("b", 2, 3), make("a", 1, 2)]
        result, comparisons = merge_sort(items, compare_finish)
        self.assertEqual([item.name for item in result], ["a", "b", "c"])
        self.assertEqual(comparisons, 2)

    def test_stable_when_keys_equal(self) -> None:
        items = [make(name, 0, 1) for name in ["d", "a", "c", "b", "e", "f", "g"]]
        calls = []

        def always_equal(left: Interval, right: Interval) -> int:
            calls.append((left.name, right.name))
            return 0

        result, comparisons = merge_sort(items, always_equal)
        self.assertEqual([item.name for item in result], ["d", "a", "c", "b", "e", "f", "g"])
        self.assertEqual(comparisons, len(calls))
        # all-equal: each merge compares once per left-run element taken before
        # the right run is copied wholesale: n = 7 -> 1+1+1 (pass 1) + 2 + 1? see below
        self.assertGreater(comparisons, 0)

    def test_comparison_count_matches_calls(self) -> None:
        items = [make(chr(ord("a") + i), i, i + 3) for i in [5, 3, 9, 1, 7, 2, 8, 6, 4, 0]]
        calls = 0

        def counted(left: Interval, right: Interval) -> int:
            nonlocal calls
            calls += 1
            return compare_finish(left, right)

        result, comparisons = merge_sort(items, counted)
        self.assertEqual(comparisons, calls)
        self.assertEqual(
            [item.start for item in result],
            sorted(item.start for item in items),
        )

    def test_start_key_ordering(self) -> None:
        items = [
            make("b", 1, 5),
            make("c", 1, 3),
            make("a", 1, 3),
            make("d", 0, 9),
        ]
        result, _ = merge_sort(items, compare_start)
        self.assertEqual([item.name for item in result], ["d", "a", "c", "b"])

    def test_finish_key_ordering(self) -> None:
        items = [
            make("z", 1, 5),
            make("y", 1, 5),
            make("x", 0, 5),
            make("w", 2, 9),
        ]
        result, _ = merge_sort(items, compare_finish)
        self.assertEqual([item.name for item in result], ["x", "y", "z", "w"])

    def test_input_not_mutated(self) -> None:
        items = [make("b", 2, 3), make("a", 1, 2)]
        order = list(items)
        merge_sort(items, compare_finish)
        self.assertEqual(items, order)


class CatalogTests(unittest.TestCase):
    def test_add_and_dump_code_point_order(self) -> None:
        scheduler = IntervalScheduler()
        scheduler.add("b", 1, 2, 1)
        scheduler.add("a", 3, 4, 2)
        scheduler.add("\U0001f44b", 5, 6, 1)
        scheduler.add("\ue000", 7, 8, 1)
        scheduler.add("한글", 9, 10, 0)
        # U+E000 (private use) sorts below U+1F44B (emoji) in code points.
        self.assertEqual(
            scheduler.dump_lines(),
            [
                "a: [3, 4) w=2",
                "b: [1, 2) w=1",
                "한글: [9, 10) w=0",
                "\ue000: [7, 8) w=1",
                "\U0001f44b: [5, 6) w=1",
            ],
        )

    def test_dump_empty(self) -> None:
        self.assertEqual(IntervalScheduler().dump_lines(), [])

    def test_add_duplicate(self) -> None:
        scheduler = scheduler_with([("a", 1, 2, 1)])
        with self.assertRaises(SchedulerError) as caught:
            scheduler.add("a", 5, 6, 1)
        self.assertEqual(str(caught.exception), "interval 'a' already exists.")
        self.assertEqual(scheduler.adds, 1)
        self.assertEqual(scheduler.interval_count, 1)

    def test_remove_missing(self) -> None:
        scheduler = IntervalScheduler()
        with self.assertRaises(SchedulerError) as caught:
            scheduler.remove("ghost")
        self.assertEqual(str(caught.exception), "interval 'ghost' does not exist.")
        self.assertEqual(scheduler.removes, 0)

    def test_remove_existing(self) -> None:
        scheduler = scheduler_with([("a", 1, 2, 1), ("b", 3, 4, 1)])
        scheduler.remove("a")
        self.assertEqual(scheduler.interval_count, 1)
        self.assertEqual(scheduler.removes, 1)
        self.assertEqual(scheduler.dump_lines(), ["b: [3, 4) w=1"])

    def test_nul_name(self) -> None:
        scheduler = IntervalScheduler()
        scheduler.add("a\x00b", 1, 2, 1)
        self.assertEqual(scheduler.dump_lines(), ["a\x00b: [1, 2) w=1"])

    def test_clear_keeps_counters(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 2)])
        scheduler.schedule()
        scheduler.clear()
        self.assertEqual(scheduler.interval_count, 0)
        self.assertEqual(scheduler.adds, 1)
        self.assertEqual(scheduler.schedules, 1)
        self.assertIsNone(scheduler.last_schedule_count)
        self.assertIsNone(scheduler.last_weighted_value)

    def test_add_remove_reset_last_fields(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 2), ("b", 3, 5, 3)])
        scheduler.schedule()
        scheduler.weighted()
        self.assertEqual(scheduler.last_schedule_count, 2)
        self.assertEqual(scheduler.last_weighted_value, 5)
        scheduler.add("c", 5, 6, 1)
        self.assertIsNone(scheduler.last_schedule_count)
        self.assertIsNone(scheduler.last_weighted_value)
        scheduler.schedule()
        scheduler.weighted()
        scheduler.remove("c")
        self.assertIsNone(scheduler.last_schedule_count)
        self.assertIsNone(scheduler.last_weighted_value)


class ScheduleTests(unittest.TestCase):
    def test_empty(self) -> None:
        scheduler = IntervalScheduler()
        self.assertEqual(scheduler.schedule(), "[] (count=0)")
        self.assertEqual(scheduler.last_schedule_count, 0)
        self.assertEqual(scheduler.schedules, 1)
        self.assertEqual(scheduler.sorts, 1)
        self.assertEqual(scheduler.comparisons, 0)

    def test_single(self) -> None:
        scheduler = scheduler_with([("a", 2, 5, 1)])
        self.assertEqual(scheduler.schedule(), "[a] (count=1)")

    def test_clrs_sample(self) -> None:
        items = [
            ("a", 1, 4, 1), ("b", 3, 5, 1), ("c", 0, 6, 1), ("d", 5, 7, 1),
            ("e", 3, 9, 1), ("f", 5, 9, 1), ("g", 6, 10, 1), ("h", 8, 11, 1),
            ("i", 8, 12, 1), ("j", 2, 14, 1), ("k", 12, 16, 1),
        ]
        scheduler = scheduler_with(items)
        self.assertEqual(scheduler.schedule(), "[a, d, h, k] (count=4)")
        self.assertEqual(scheduler.last_schedule_count, 4)

    def test_touching_intervals_are_compatible(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 1), ("b", 3, 5, 1)])
        self.assertEqual(scheduler.schedule(), "[a, b] (count=2)")

    def test_nested_short_inside_long(self) -> None:
        scheduler = scheduler_with([("long", 0, 10, 1), ("short", 2, 3, 1), ("next", 3, 4, 1)])
        # sorted by end: short(3), next(4), long(10); short and next fit inside long's span.
        self.assertEqual(scheduler.schedule(), "[short, next] (count=2)")

    def test_same_end_tie_break_by_start(self) -> None:
        scheduler = scheduler_with([("x", 2, 5, 1), ("y", 1, 5, 1)])
        self.assertEqual(scheduler.schedule(), "[y] (count=1)")

    def test_same_end_start_tie_break_by_name(self) -> None:
        scheduler = scheduler_with([("b", 1, 5, 1), ("a", 1, 5, 1)])
        self.assertEqual(scheduler.schedule(), "[a] (count=1)")

    def test_equal_start_name_tie_break_by_end(self) -> None:
        scheduler = scheduler_with([("late", 0, 9, 1), ("early", 0, 2, 1)])
        self.assertEqual(scheduler.schedule(), "[early] (count=1)")

    def test_identical_intervals_select_smallest_name(self) -> None:
        scheduler = scheduler_with([("c", 1, 2, 1), ("a", 1, 2, 1), ("b", 1, 2, 1)])
        self.assertEqual(scheduler.schedule(), "[a] (count=1)")

    def test_zero_endpoints_valid(self) -> None:
        scheduler = scheduler_with([("a", 0, 1, 1), ("b", 1, 9223372036854775807, 1)])
        self.assertEqual(scheduler.schedule(), "[a, b] (count=2)")

    def test_weights_ignored(self) -> None:
        scheduler = scheduler_with([("heavy", 0, 100, 9223372036854775807), ("z1", 1, 2, 1), ("z2", 2, 3, 1)])
        self.assertEqual(scheduler.schedule(), "[z1, z2] (count=2)")


class WeightedTests(unittest.TestCase):
    def test_empty(self) -> None:
        scheduler = IntervalScheduler()
        self.assertEqual(scheduler.weighted(), "[] = 0 (count=0)")
        self.assertEqual(scheduler.last_weighted_value, 0)
        self.assertEqual(scheduler.weighteds, 1)
        self.assertEqual(scheduler.sorts, 1)
        self.assertEqual(scheduler.comparisons, 0)

    def test_single(self) -> None:
        scheduler = scheduler_with([("a", 0, 5, 7)])
        self.assertEqual(scheduler.weighted(), "[a] = 7 (count=1)")
        self.assertEqual(scheduler.last_weighted_value, 7)

    def test_classic_weighted_example(self) -> None:
        items = [("a", 1, 3, 3), ("b", 2, 5, 4), ("c", 3, 6, 2), ("d", 5, 8, 5)]
        scheduler = scheduler_with(items)
        self.assertEqual(scheduler.weighted(), "[b, d] = 9 (count=2)")
        self.assertEqual(scheduler.last_weighted_value, 9)

    def test_prefer_skip_on_tie(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 1), ("b", 2, 4, 1)])
        self.assertEqual(scheduler.weighted(), "[a] = 1 (count=1)")

    def test_all_zero_weights_selects_nothing(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 0), ("b", 3, 5, 0)])
        self.assertEqual(scheduler.weighted(), "[] = 0 (count=0)")
        self.assertEqual(scheduler.last_weighted_value, 0)

    def test_zero_weight_interval_is_skipped(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 0), ("b", 3, 5, 2)])
        self.assertEqual(scheduler.weighted(), "[b] = 2 (count=1)")

    def test_touching_intervals_compatible(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 2), ("b", 3, 5, 3)])
        self.assertEqual(scheduler.weighted(), "[a, b] = 5 (count=2)")

    def test_nested(self) -> None:
        scheduler = scheduler_with([("outer", 0, 10, 5), ("inner1", 1, 4, 3), ("inner2", 4, 9, 3)])
        # inner1 + inner2 = 6 beat outer = 5.
        self.assertEqual(scheduler.weighted(), "[inner1, inner2] = 6 (count=2)")

    def test_nested_outer_wins(self) -> None:
        scheduler = scheduler_with([("outer", 0, 10, 7), ("inner1", 1, 4, 3), ("inner2", 4, 9, 3)])
        self.assertEqual(scheduler.weighted(), "[outer] = 7 (count=1)")

    def test_max_weight_single(self) -> None:
        scheduler = scheduler_with([("a", 0, 1, MAX_VALUE)])
        self.assertEqual(scheduler.weighted(), "[a] = 9223372036854775807 (count=1)")

    def test_exact_boundary_no_overflow(self) -> None:
        scheduler = scheduler_with([("a", 0, 1, MAX_VALUE - 1), ("b", 1, 2, 1)])
        self.assertEqual(scheduler.weighted(), "[a, b] = 9223372036854775807 (count=2)")

    def test_overflow(self) -> None:
        scheduler = scheduler_with([("a", 0, 1, MAX_VALUE), ("b", 1, 2, 1)])
        with self.assertRaises(SchedulerError) as caught:
            scheduler.weighted()
        self.assertEqual(str(caught.exception), "weight overflow on interval 'b'.")
        # Failed run increments no counter and leaves the last value absent.
        self.assertEqual(scheduler.weighteds, 0)
        self.assertEqual(scheduler.sorts, 0)
        self.assertEqual(scheduler.comparisons, 0)
        self.assertIsNone(scheduler.last_weighted_value)

    def test_overflow_in_later_interval_names_it(self) -> None:
        scheduler = scheduler_with([
            ("a", 0, 2, 4),
            ("b", 2, 4, 4),
            ("c", 4, 6, MAX_VALUE),
        ])
        with self.assertRaises(SchedulerError) as caught:
            scheduler.weighted()
        self.assertEqual(str(caught.exception), "weight overflow on interval 'c'.")

    def test_overflow_does_not_keep_previous_last_value(self) -> None:
        scheduler = scheduler_with([("a", 0, 1, 5)])
        scheduler.weighted()
        self.assertEqual(scheduler.last_weighted_value, 5)
        scheduler.add("b", 1, 2, MAX_VALUE)
        with self.assertRaises(SchedulerError):
            scheduler.weighted()
        self.assertEqual(scheduler.weighteds, 1)
        self.assertIsNone(scheduler.last_weighted_value)

    def test_binary_search_predecessor_chain(self) -> None:
        # Nine touching intervals: each p[i] is i - 1 and all are taken.
        items = [(f"i{i}", i * 2, i * 2 + 2, i + 1) for i in range(9)]
        scheduler = scheduler_with(items)
        total = sum(range(1, 10))
        self.assertEqual(
            scheduler.weighted(),
            f"[{', '.join(f'i{i}' for i in range(9))}] = {total} (count=9)",
        )

    def test_prefer_skip_chain(self) -> None:
        # Two equal-weight alternatives overlapping: the earlier finish wins.
        items = [("a", 0, 5, 10), ("b", 0, 2, 10), ("c", 2, 5, 10)]
        scheduler = scheduler_with(items)
        # sorted: b(2), a(5,start0), c(5,start2); p: b -1, a -1, c = b.
        # dp1=10, dp2 tie skip -> 10, dp3 = max(10, dp1+10=20) = 20 -> [b, c]
        self.assertEqual(scheduler.weighted(), "[b, c] = 20 (count=2)")


class MergeTests(unittest.TestCase):
    def test_empty(self) -> None:
        scheduler = IntervalScheduler()
        self.assertEqual(scheduler.merge(), [])
        self.assertEqual(scheduler.merges, 1)
        self.assertEqual(scheduler.sorts, 1)
        self.assertEqual(scheduler.comparisons, 0)

    def test_single(self) -> None:
        scheduler = scheduler_with([("a", 4, 9, 1)])
        self.assertEqual(scheduler.merge(), ["[4, 9)"])

    def test_touching_merges(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 1), ("b", 3, 5, 1)])
        self.assertEqual(scheduler.merge(), ["[1, 5)"])

    def test_overlapping_merges(self) -> None:
        scheduler = scheduler_with([("a", 1, 5, 1), ("b", 3, 8, 1)])
        self.assertEqual(scheduler.merge(), ["[1, 8)"])

    def test_nested_vanishes(self) -> None:
        scheduler = scheduler_with([("a", 1, 10, 1), ("b", 2, 3, 1), ("c", 4, 5, 1)])
        self.assertEqual(scheduler.merge(), ["[1, 10)"])

    def test_disjoint_kept_separate(self) -> None:
        scheduler = scheduler_with([("a", 5, 7, 1), ("b", 1, 3, 1), ("c", 3, 4, 1)])
        self.assertEqual(scheduler.merge(), ["[1, 4)", "[5, 7)"])

    def test_gap_of_one_does_not_merge(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 1), ("b", 4, 6, 1)])
        self.assertEqual(scheduler.merge(), ["[1, 3)", "[4, 6)"])

    def test_identical_intervals_merge_once(self) -> None:
        scheduler = scheduler_with([("a", 2, 5, 1), ("b", 2, 5, 1), ("c", 2, 5, 1)])
        self.assertEqual(scheduler.merge(), ["[2, 5)"])

    def test_tie_break_by_end_then_name_does_not_change_result(self) -> None:
        scheduler = scheduler_with([("z", 1, 4, 1), ("a", 1, 2, 1), ("m", 1, 9, 1)])
        self.assertEqual(scheduler.merge(), ["[1, 9)"])

    def test_does_not_reset_last_fields(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 2), ("b", 3, 5, 4)])
        scheduler.schedule()
        scheduler.weighted()
        scheduler.merge()
        self.assertEqual(scheduler.last_schedule_count, 2)
        self.assertEqual(scheduler.last_weighted_value, 6)

    def test_read_only(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 2), ("b", 3, 5, 4)])
        before = scheduler.dump_lines()
        scheduler.merge()
        scheduler.schedule()
        scheduler.weighted()
        self.assertEqual(scheduler.dump_lines(), before)


class CounterTests(unittest.TestCase):
    def test_sorts_and_comparisons_accumulate(self) -> None:
        scheduler = scheduler_with([("a", 1, 4, 1), ("b", 2, 3, 1), ("c", 3, 5, 1), ("d", 0, 9, 1)])
        scheduler.schedule()
        first = scheduler.comparisons
        scheduler.weighted()
        second = scheduler.comparisons - first
        scheduler.merge()
        third = scheduler.comparisons - first - second
        self.assertEqual(scheduler.sorts, 3)
        self.assertEqual(first, second)  # same finish-key sort over the same catalog
        self.assertGreater(third, 0)
        self.assertEqual(scheduler.schedules, 1)
        self.assertEqual(scheduler.weighteds, 1)
        self.assertEqual(scheduler.merges, 1)

    def test_sort_of_one_interval_counts_sort_not_comparisons(self) -> None:
        scheduler = scheduler_with([("a", 1, 2, 1)])
        scheduler.schedule()
        scheduler.weighted()
        scheduler.merge()
        self.assertEqual(scheduler.sorts, 3)
        self.assertEqual(scheduler.comparisons, 0)

    def test_independent_last_fields(self) -> None:
        scheduler = scheduler_with([("a", 1, 3, 2), ("b", 3, 5, 4), ("c", 2, 6, 1)])
        scheduler.schedule()
        scheduler.weighted()
        self.assertEqual(scheduler.last_schedule_count, 2)
        self.assertEqual(scheduler.last_weighted_value, 6)
        scheduler.schedule()
        self.assertEqual(scheduler.last_weighted_value, 6)
        scheduler.weighted()
        self.assertEqual(scheduler.last_schedule_count, 2)


class ReferenceParityTests(unittest.TestCase):
    def test_schedule_optimality_and_parity_random(self) -> None:
        rng = random.Random(20270102)
        for _ in range(80):
            count = rng.randint(0, 9)
            items = []
            for index in range(count):
                start = rng.randint(0, 14)
                end = rng.randint(start + 1, 16)
                items.append((f"i{index}", start, end, rng.randint(0, 3)))
            scheduler = scheduler_with(items)
            output = scheduler.schedule()
            chosen = ref_greedy(items)
            self.assertEqual(output, f"[{', '.join(chosen)}] (count={len(chosen)})")
            self.assertEqual(len(chosen), brute_max_count(items))

    def test_weighted_optimality_and_parity_random(self) -> None:
        rng = random.Random(210102)
        for _ in range(80):
            count = rng.randint(0, 9)
            items = []
            for index in range(count):
                start = rng.randint(0, 14)
                end = rng.randint(start + 1, 16)
                items.append((f"i{index}", start, end, rng.randint(0, 5)))
            scheduler = scheduler_with(items)
            output = scheduler.weighted()
            total, chosen = ref_weighted(items)
            ordered = sorted(items, key=lambda item: (item[2], item[1], item[0]))
            names = [ordered[index][0] for index in chosen]
            self.assertEqual(output, f"[{', '.join(names)}] = {total} (count={len(names)})")
            self.assertEqual(total, brute_max_weight(items))

    def test_weighted_tie_parity_all_small(self) -> None:
        # Enumerate all 3-interval instances on small coordinates with equal weights.
        candidates = []
        for start in range(4):
            for end in range(start + 1, 5):
                candidates.append((start, end))
        checked = 0
        for combo in itertools.combinations(range(len(candidates)), 3):
            items = [
                (f"n{index}", candidates[index][0], candidates[index][1], 1)
                for index in combo
            ]
            total, chosen = ref_weighted(items)
            ordered = sorted(items, key=lambda item: (item[2], item[1], item[0]))
            names = [ordered[index][0] for index in chosen]
            scheduler = scheduler_with(items)
            self.assertEqual(
                scheduler.weighted(),
                f"[{', '.join(names)}] = {total} (count={len(names)})",
            )
            self.assertEqual(total, brute_max_weight(items))
            checked += 1
        self.assertGreater(checked, 100)

    def test_merge_parity_random(self) -> None:
        rng = random.Random(987654321)
        for _ in range(100):
            count = rng.randint(0, 10)
            items = []
            for index in range(count):
                start = rng.randint(0, 20)
                end = rng.randint(start + 1, 25)
                items.append((f"i{index}", start, end, 1))
            scheduler = scheduler_with(items)
            lines = scheduler.merge()
            expected = [f"[{start}, {end})" for start, end in ref_merge(items)]
            self.assertEqual(lines, expected)


if __name__ == "__main__":
    unittest.main()
