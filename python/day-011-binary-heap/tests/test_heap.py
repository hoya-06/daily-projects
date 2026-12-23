"""Tests for the binary heap itself: both variants, sifts, build, sort, dump."""

from __future__ import annotations

import random
import unittest

from heapops.errors import HeapError
from heapops.heap import (
    INITIAL_CAPACITY,
    VARIANTS,
    BinaryHeap,
    Entry,
    compare_keys,
    make_heap,
)


def keys(heap: BinaryHeap):
    return [key for key, _ in heap.entries()]


def labels(heap: BinaryHeap):
    return [entry.label() for entry in heap._slots[: heap.size]]


def assert_heap_property(test: unittest.TestCase, heap: BinaryHeap) -> None:
    """Checks that every parent precedes its children without moving counters."""
    for index in range(1, heap.size):
        parent = (index - 1) // 2
        child_entry = heap._slots[index]
        parent_entry = heap._slots[parent]
        test.assertIsNotNone(child_entry)
        test.assertIsNotNone(parent_entry)
        before = heap.comparisons
        precedes = heap._precedes(parent_entry, child_entry)
        heap.comparisons = before
        test.assertTrue(precedes, f"heap property broken at index {index}")


class CompareAndEntryTests(unittest.TestCase):
    def test_compare_keys_code_point_order(self) -> None:
        self.assertEqual(compare_keys("a", "a"), 0)
        self.assertEqual(compare_keys("a", "b"), -1)
        self.assertEqual(compare_keys("b", "a"), 1)
        self.assertEqual(compare_keys("", "a"), -1)
        self.assertEqual(compare_keys("10", "9"), -1)  # text order, not numeric

    def test_compare_keys_unicode(self) -> None:
        self.assertEqual(compare_keys("안녕", "👋"), -1)
        self.assertEqual(compare_keys("\ue000", "👋"), -1)  # U+E000 < U+1F44B
        self.assertEqual(compare_keys("👋", "안녕"), 1)
        self.assertEqual(compare_keys("a", "a\0b"), -1)

    def test_entry_label(self) -> None:
        self.assertEqual(Entry("k", "v", 1).label(), "k=v")
        self.assertEqual(Entry("k", "", 2).label(), "k=")
        self.assertEqual(Entry("k", "a=b", 3).label(), "k=a=b")

    def test_variants_constant(self) -> None:
        self.assertEqual(VARIANTS, ("min", "max"))

    def test_invalid_variant(self) -> None:
        with self.assertRaises(ValueError):
            BinaryHeap("median")
        with self.assertRaises(ValueError):
            make_heap("MIN")


class MinHeapTests(unittest.TestCase):
    def test_empty_heap(self) -> None:
        heap = BinaryHeap()
        self.assertEqual(heap.variant, "min")
        self.assertEqual(heap.size, 0)
        self.assertEqual(heap.capacity, 0)
        self.assertEqual(heap.entries(), [])
        self.assertFalse(heap.contains("a"))
        self.assertEqual(heap.dump_lines(), [])
        self.assertEqual(heap.sort_lines(), [])

    def test_peek_and_pop_empty_raise(self) -> None:
        heap = BinaryHeap()
        with self.assertRaises(HeapError) as caught:
            heap.peek()
        self.assertEqual(str(caught.exception), "heap is empty.")
        with self.assertRaises(HeapError) as caught:
            heap.pop()
        self.assertEqual(str(caught.exception), "heap is empty.")

    def test_push_keeps_root_minimum(self) -> None:
        heap = BinaryHeap("min")
        for key in ("30", "10", "50", "20", "40"):
            heap.push(key, "v" + key)
            self.assertEqual(heap.peek().key, min(keys(heap)))
            assert_heap_property(self, heap)

    def test_pop_order_ascending(self) -> None:
        heap = BinaryHeap("min")
        for key in ("5", "1", "4", "1", "3"):
            heap.push(key, "x")
        popped = [heap.pop().key for _ in range(5)]
        self.assertEqual(popped, ["1", "1", "3", "4", "5"])
        self.assertEqual(heap.size, 0)
        self.assertEqual(heap.capacity, INITIAL_CAPACITY)

    def test_equal_keys_pop_in_insertion_order_fifo(self) -> None:
        heap = BinaryHeap("min")
        heap.push("7", "first")
        heap.push("3", "low")
        heap.push("7", "second")
        heap.push("7", "third")
        heap.push("3", "low2")
        popped = [heap.pop().value for _ in range(5)]
        self.assertEqual(popped, ["low", "low2", "first", "second", "third"])

    def test_peek_does_not_remove(self) -> None:
        heap = BinaryHeap("min")
        heap.push("2", "b")
        heap.push("1", "a")
        self.assertEqual(heap.peek().label(), "1=a")
        self.assertEqual(heap.peek().label(), "1=a")
        self.assertEqual(heap.size, 2)

    def test_contains_scans_and_counts(self) -> None:
        heap = BinaryHeap("min")
        heap.push("5", "e")
        heap.push("1", "a")
        heap.push("3", "c")
        before = heap.comparisons
        self.assertTrue(heap.contains("3"))
        self.assertGreaterEqual(heap.comparisons - before, 1)
        self.assertLessEqual(heap.comparisons - before, 3)
        self.assertFalse(heap.contains("9"))
        self.assertEqual(heap.size, 3)
        self.assertEqual(heap.comparisons - before, 3 + 3)

    def test_contains_detects_key_not_value(self) -> None:
        heap = BinaryHeap("min")
        heap.push("a", "value")
        self.assertTrue(heap.contains("a"))
        self.assertFalse(heap.contains("value"))

    def test_delete_missing_key_raises(self) -> None:
        heap = BinaryHeap("min")
        heap.push("a", "1")
        before = heap.size
        with self.assertRaises(HeapError) as caught:
            heap.delete("ghost")
        self.assertEqual(str(caught.exception), "key 'ghost' not found.")
        self.assertEqual(heap.size, before)

    def test_delete_on_empty_raises_not_found(self) -> None:
        heap = BinaryHeap("min")
        with self.assertRaises(HeapError) as caught:
            heap.delete("x")
        self.assertEqual(str(caught.exception), "key 'x' not found.")

    def test_delete_root_repairs_by_sift_down(self) -> None:
        heap = BinaryHeap("min")
        for key in ("4", "2", "6", "1", "3", "5", "7"):
            heap.push(key, "v" + key)
        heap.delete("1")
        self.assertEqual(heap.size, 6)
        assert_heap_property(self, heap)
        popped = [heap.pop().key for _ in range(6)]
        self.assertEqual(popped, ["2", "3", "4", "5", "6", "7"])

    def test_delete_middle_repairs_and_keeps_order(self) -> None:
        heap = BinaryHeap("min")
        for key in ("1", "5", "2", "9", "3", "7", "8"):
            heap.push(key, "v" + key)
        heap.delete("5")
        assert_heap_property(self, heap)
        popped = [heap.pop().key for _ in range(6)]
        self.assertEqual(popped, ["1", "2", "3", "7", "8", "9"])

    def test_delete_last_element_no_swap_or_sift(self) -> None:
        heap = BinaryHeap("min")
        heap.push("2", "b")
        heap.push("1", "a")
        heap.push("3", "c")
        swaps_before = heap.swaps
        sift_ups_before = heap.sift_ups
        sift_downs_before = heap.sift_downs
        last_key = heap._slots[heap.size - 1].key
        heap.delete(last_key)
        self.assertEqual(heap.swaps, swaps_before)
        self.assertEqual(heap.sift_ups, sift_ups_before)
        self.assertEqual(heap.sift_downs, sift_downs_before)
        self.assertEqual(heap.size, 2)

    def test_delete_last_element_swaps_and_sifts_down_when_it_belongs_below(self) -> None:
        heap = BinaryHeap("min")
        for key in ("1", "2", "3", "4", "5"):
            heap.push(key, "v" + key)
        # Array [1, 2, 3, 4, 5]; delete "2" at index 1: 5 moves into slot 1 and
        # sifts down past child 4.
        sift_ups_before = heap.sift_ups
        sift_downs_before = heap.sift_downs
        swaps_before = heap.swaps
        heap.delete("2")
        self.assertEqual(heap.sift_ups, sift_ups_before + 1)  # tried up, no move
        self.assertEqual(heap.sift_downs, sift_downs_before + 1)
        self.assertGreater(heap.swaps, swaps_before)
        assert_heap_property(self, heap)
        self.assertEqual([heap.pop().key for _ in range(4)], ["1", "3", "4", "5"])

    def test_delete_middle_sifts_up_when_last_belongs_above(self) -> None:
        heap = BinaryHeap("min")
        heap.build(
            [("a", "1"), ("k", "2"), ("b", "3"), ("l", "4"), ("m", "5"), ("c", "6"), ("d", "7")]
        )
        # Layout stays [a, k, b, l, m, c, d]; deleting l (index 3) moves the
        # last element d into slot 3 and it sifts up past its parent k.
        sift_ups_before = heap.sift_ups
        sift_downs_before = heap.sift_downs
        heap.delete("l")
        self.assertEqual(heap.sift_ups, sift_ups_before + 1)
        self.assertEqual(heap.sift_downs, sift_downs_before)
        assert_heap_property(self, heap)
        self.assertEqual(heap.size, 6)
        self.assertEqual(
            [heap.pop().key for _ in range(6)], ["a", "b", "c", "d", "k", "m"]
        )

    def test_delete_single_element(self) -> None:
        heap = BinaryHeap("min")
        heap.push("only", "v")
        heap.delete("only")
        self.assertEqual(heap.size, 0)
        self.assertEqual(heap.entries(), [])

    def test_delete_duplicate_removes_first_in_array_order(self) -> None:
        heap = BinaryHeap("min")
        heap.push("k", "one")
        heap.push("k", "two")
        heap.push("k", "three")
        before = labels(heap)
        heap.delete("k")
        self.assertEqual(heap.size, 2)
        after = labels(heap)
        removed = [label for label in before if label not in after]
        self.assertEqual(len(removed), 1)
        self.assertEqual(before.index(removed[0]), 0)

    def test_duplicate_delete_specific(self) -> None:
        heap = BinaryHeap("min")
        heap.push("a", "first")
        heap.push("b", "mid")
        heap.push("a", "second")
        heap.push("c", "last")
        # Array order is [a:first, b:mid, a:second, c:last]; delete removes the
        # first match in array order, so "first" goes and the heap repairs.
        heap.delete("a")
        self.assertEqual(heap.size, 3)
        self.assertEqual([heap.pop().value for _ in range(3)], ["second", "mid", "last"])

    def test_clear_empties_but_keeps_capacity_and_counters(self) -> None:
        heap = BinaryHeap("min")
        for index in range(10):
            heap.push(str(index), "v")
        capacity = heap.capacity
        comparisons = heap.comparisons
        heap.clear()
        self.assertEqual(heap.size, 0)
        self.assertEqual(heap.capacity, capacity)
        self.assertEqual(heap.comparisons, comparisons)
        self.assertEqual(heap.dump_lines(), [])
        self.assertEqual(heap.entries(), [])

    def test_capacity_grows_by_doubling(self) -> None:
        heap = BinaryHeap("min")
        self.assertEqual(heap.capacity, 0)
        heap.push("1", "a")
        self.assertEqual(heap.capacity, 8)
        self.assertEqual(heap.reallocations, 1)
        for index in range(2, 9):
            heap.push(str(index), "v")
        self.assertEqual(heap.capacity, 8)
        heap.push("9", "v")
        self.assertEqual(heap.capacity, 16)
        self.assertEqual(heap.reallocations, 2)
        for index in range(10, 17):
            heap.push(str(index), "v")
        self.assertEqual(heap.capacity, 16)
        heap.push("17", "v")
        self.assertEqual(heap.capacity, 32)
        self.assertEqual(heap.reallocations, 3)

    def test_build_replaces_contents_and_heapifies(self) -> None:
        heap = BinaryHeap("min")
        heap.push("old", "x")
        heap.build([("9", "i"), ("4", "d"), ("7", "g"), ("1", "a"), ("8", "h")])
        self.assertEqual(heap.size, 5)
        self.assertEqual(heap.capacity, 8)
        self.assertEqual(heap.reallocations, 1)
        assert_heap_property(self, heap)
        self.assertEqual(heap.peek().key, "1")
        self.assertEqual(heap.pop().key, "1")
        self.assertEqual(heap.pop().key, "4")

    def test_build_assigns_sequence_in_listed_order(self) -> None:
        heap = BinaryHeap("min")
        heap.build([("5", "first"), ("5", "second"), ("5", "third")])
        self.assertEqual([heap.pop().value for _ in range(3)], ["first", "second", "third"])

    def test_build_grows_capacity_in_one_reallocation(self) -> None:
        heap = BinaryHeap("min")
        heap.build([(str(index), "v") for index in range(20)])
        self.assertEqual(heap.capacity, 32)
        self.assertEqual(heap.reallocations, 1)

    def test_build_empty_list_clears_size(self) -> None:
        heap = BinaryHeap("min")
        heap.push("a", "1")
        heap.build([])
        self.assertEqual(heap.size, 0)
        self.assertEqual(heap.entries(), [])

    def test_build_with_duplicates_fifo(self) -> None:
        heap = BinaryHeap("min")
        heap.build([("2", "b"), ("1", "x"), ("2", "c"), ("1", "y")])
        self.assertEqual([heap.pop().value for _ in range(4)], ["x", "y", "b", "c"])

    def test_sort_is_non_destructive_and_ordered(self) -> None:
        heap = BinaryHeap("min")
        for key in ("30", "10", "20", "10"):
            heap.push(key, "v" + key)
        before = labels(heap)
        lines = heap.sort_lines()
        self.assertEqual(lines, ["10=v10", "10=v10", "20=v20", "30=v30"])
        self.assertEqual(labels(heap), before)
        self.assertEqual(heap.size, 4)

    def test_sort_does_not_change_heap_after_repeated_calls(self) -> None:
        heap = BinaryHeap("min")
        heap.build([("3", "c"), ("1", "a"), ("2", "b")])
        first = heap.sort_lines()
        second = heap.sort_lines()
        self.assertEqual(first, ["1=a", "2=b", "3=c"])
        self.assertEqual(second, first)
        self.assertEqual([heap.pop().label() for _ in range(3)], first)

    def test_sort_single_and_empty(self) -> None:
        heap = BinaryHeap("min")
        self.assertEqual(heap.sort_lines(), [])
        heap.push("x", "y")
        self.assertEqual(heap.sort_lines(), ["x=y"])

    def test_sort_counts_work(self) -> None:
        heap = BinaryHeap("min")
        heap.build([("1", "a"), ("2", "b"), ("3", "c")])
        before = (heap.comparisons, heap.swaps, heap.sift_downs)
        heap.sort_lines()
        after = (heap.comparisons, heap.swaps, heap.sift_downs)
        self.assertGreater(after[0], before[0])
        self.assertGreater(after[1], before[1])
        self.assertGreater(after[2], before[2])

    def test_sort_tie_order_is_fifo(self) -> None:
        heap = BinaryHeap("min")
        heap.build([("1", "a"), ("1", "b"), ("1", "c")])
        self.assertEqual(heap.sort_lines(), ["1=a", "1=b", "1=c"])

    def test_dump_tree_layout(self) -> None:
        heap = BinaryHeap("min")
        for key, value in (("30", "c"), ("10", "a"), ("50", "e"), ("20", "b"), ("40", "d")):
            heap.push(key, value)
        self.assertEqual(
            heap.dump_lines(),
            [
                "0: 10=a",
                "  1: 20=b",
                "    3: 30=c",
                "    4: 40=d",
                "  2: 50=e",
            ],
        )

    def test_dump_empty_and_single(self) -> None:
        heap = BinaryHeap("min")
        self.assertEqual(heap.dump_lines(), [])
        heap.push("a", "1")
        self.assertEqual(heap.dump_lines(), ["0: a=1"])

    def test_unusual_keys_and_values(self) -> None:
        heap = BinaryHeap("min")
        heap.push("a=b", "c=d")
        heap.push("해시#", "값")
        heap.push("👋", "반가워")
        heap.push("\ue000", "private")
        heap.push("a\0b", "nul")
        popped = [heap.pop().key for _ in range(5)]
        self.assertEqual(popped, sorted(popped))

    def test_sift_counters(self) -> None:
        heap = BinaryHeap("min")
        heap.push("2", "b")
        heap.push("3", "c")
        heap.push("1", "a")
        # push 2: sift_up on root (0 comparisons, no swap)
        # push 3: compared with 2, stops (1 comparison)
        # push 1: compared with 2, swaps once (1 comparison, 1 swap)
        self.assertEqual(heap.sift_ups, 3)
        self.assertEqual(heap.swaps, 1)
        self.assertEqual(heap.comparisons, 2)
        self.assertEqual(heap.sift_downs, 0)

    def test_max_heap_variant_property(self) -> None:
        heap = BinaryHeap("max")
        for key in ("3", "1", "4", "1", "5", "9", "2", "6"):
            heap.push(key, "v")
            self.assertEqual(heap.peek().key, max(keys(heap)))
            assert_heap_property(self, heap)
        popped = [heap.pop().key for _ in range(8)]
        self.assertEqual(popped, ["9", "6", "5", "4", "3", "2", "1", "1"])

    def test_max_heap_ties_are_still_fifo(self) -> None:
        heap = BinaryHeap("max")
        heap.push("5", "first")
        heap.push("5", "second")
        heap.push("1", "low")
        heap.push("5", "third")
        self.assertEqual(
            [heap.pop().value for _ in range(4)], ["first", "second", "third", "low"]
        )

    def test_max_heap_sort_descending(self) -> None:
        heap = BinaryHeap("max")
        for key in ("1", "3", "2", "5", "4"):
            heap.push(key, "v" + key)
        self.assertEqual(heap.sort_lines(), ["5=v5", "4=v4", "3=v3", "2=v2", "1=v1"])
        self.assertEqual([heap.pop().key for _ in range(5)], ["5", "4", "3", "2", "1"])

    def test_max_heap_build_and_delete(self) -> None:
        heap = BinaryHeap("max")
        heap.build([("4", "d"), ("9", "i"), ("1", "a"), ("7", "g"), ("3", "c"), ("8", "h")])
        assert_heap_property(self, heap)
        self.assertEqual(heap.peek().key, "9")
        heap.delete("9")
        assert_heap_property(self, heap)
        heap.delete("1")
        assert_heap_property(self, heap)
        self.assertEqual([heap.pop().key for _ in range(4)], ["8", "7", "4", "3"])


class RandomizedTests(unittest.TestCase):
    def test_random_min_heap_matches_sorted_order(self) -> None:
        rng = random.Random(1234)
        for _ in range(5):
            heap = BinaryHeap("min")
            keys_in = []
            for index in range(120):
                key = rng.choice(["a", "b", "c", "d", "e", "z", "안", "👋"])
                heap.push(key, str(index))
                keys_in.append(key)
                assert_heap_property(self, heap)
            self.assertEqual([heap.pop().key for _ in range(120)], sorted(keys_in))

    def test_random_max_heap_matches_sorted_order(self) -> None:
        rng = random.Random(4321)
        for _ in range(5):
            heap = BinaryHeap("max")
            keys_in = []
            for index in range(120):
                key = rng.choice(["a", "b", "c", "d", "e", "z", "안", "👋"])
                heap.push(key, str(index))
                keys_in.append(key)
                assert_heap_property(self, heap)
            self.assertEqual([heap.pop().key for _ in range(120)], sorted(keys_in, reverse=True))

    def test_random_build_and_delete_keeps_order(self) -> None:
        rng = random.Random(99)
        for _ in range(5):
            pairs = [(str(rng.randrange(20)), str(index)) for index in range(60)]
            heap = BinaryHeap("min")
            heap.build(pairs)
            assert_heap_property(self, heap)
            remaining_keys = sorted(key for key, _ in pairs)
            for _ in range(20):
                key = rng.choice(remaining_keys)
                heap.delete(key)
                remaining_keys.remove(key)
                assert_heap_property(self, heap)
                self.assertEqual(heap.size, len(remaining_keys))
            popped = [heap.pop().key for _ in range(heap.size)]
            self.assertEqual(popped, remaining_keys)

    def test_sort_matches_pop_order(self) -> None:
        rng = random.Random(7)
        for variant in ("min", "max"):
            heap = BinaryHeap(variant)
            paired = [(str(rng.randrange(15)), str(index)) for index in range(40)]
            heap.build(paired)
            sorted_lines = heap.sort_lines()
            popped_lines = [heap.pop().label() for _ in range(40)]
            self.assertEqual(sorted_lines, popped_lines)


if __name__ == "__main__":
    unittest.main()
