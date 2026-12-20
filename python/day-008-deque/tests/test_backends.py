"""Tests for the two deque backends, run against the same contract."""

from __future__ import annotations

import unittest

from dequeops.backends import INITIAL_CAPACITY, ArrayDeque, LinkedDeque, make_deque
from dequeops.errors import DequeError


class BackendContract:
    """Behaviour both backends must share, tested by subclassing."""

    def make(self, limit=None):
        raise NotImplementedError

    def test_new_deque_is_empty(self) -> None:
        deque = self.make()
        self.assertEqual(deque.size, 0)
        self.assertTrue(deque.is_empty())
        self.assertEqual(deque.values(), [])

    def test_push_back_and_peek_back(self) -> None:
        deque = self.make()
        deque.push_back("a")
        deque.push_back("b")
        self.assertEqual(deque.size, 2)
        self.assertEqual(deque.peek_back(), "b")
        self.assertEqual(deque.peek_front(), "a")
        self.assertEqual(deque.values(), ["a", "b"])

    def test_push_front_puts_value_first(self) -> None:
        deque = self.make()
        deque.push_back("b")
        deque.push_front("a")
        self.assertEqual(deque.values(), ["a", "b"])
        self.assertEqual(deque.peek_front(), "a")

    def test_pop_front_returns_oldest_pushed_first(self) -> None:
        deque = self.make()
        deque.push_back("a")
        deque.push_back("b")
        deque.push_front("z")
        self.assertEqual(deque.pop_front(), "z")
        self.assertEqual(deque.pop_front(), "a")
        self.assertEqual(deque.size, 1)

    def test_pop_back_returns_last(self) -> None:
        deque = self.make()
        deque.push_back("a")
        deque.push_back("b")
        deque.push_front("z")
        self.assertEqual(deque.pop_back(), "b")
        self.assertEqual(deque.pop_back(), "a")
        self.assertEqual(deque.pop_back(), "z")
        self.assertTrue(deque.is_empty())

    def test_interleaved_ends(self) -> None:
        deque = self.make()
        for value in ["1", "2", "3"]:
            deque.push_back(value)
        deque.push_front("0")
        deque.push_back("4")
        self.assertEqual(deque.values(), ["0", "1", "2", "3", "4"])
        self.assertEqual(deque.pop_back(), "4")
        self.assertEqual(deque.pop_front(), "0")
        self.assertEqual(deque.values(), ["1", "2", "3"])

    def test_get_every_position(self) -> None:
        deque = self.make()
        for value in ["a", "b", "c", "d"]:
            deque.push_back(value)
        self.assertEqual([deque.get(i) for i in range(4)], ["a", "b", "c", "d"])

    def test_get_after_rotation(self) -> None:
        deque = self.make()
        for value in ["a", "b", "c", "d", "e"]:
            deque.push_back(value)
        deque.pop_front()
        deque.pop_front()
        deque.push_back("f")
        self.assertEqual(deque.values(), ["c", "d", "e", "f"])
        self.assertEqual(deque.get(0), "c")
        self.assertEqual(deque.get(3), "f")
        self.assertEqual(deque.get(2), "e")

    def test_get_out_of_range(self) -> None:
        deque = self.make()
        deque.push_back("a")
        with self.assertRaises(DequeError) as caught:
            deque.get(1)
        self.assertEqual(str(caught.exception), "index 1 is out of range for size 1.")

    def test_get_empty_deque(self) -> None:
        deque = self.make()
        with self.assertRaises(DequeError) as caught:
            deque.get(0)
        self.assertEqual(str(caught.exception), "index 0 is out of range for size 0.")

    def test_pop_front_underflow_message(self) -> None:
        deque = self.make()
        with self.assertRaises(DequeError) as caught:
            deque.pop_front()
        self.assertEqual(str(caught.exception), "pop_front on an empty deque.")

    def test_pop_back_underflow_message(self) -> None:
        deque = self.make()
        with self.assertRaises(DequeError) as caught:
            deque.pop_back()
        self.assertEqual(str(caught.exception), "pop_back on an empty deque.")

    def test_peek_front_underflow_message(self) -> None:
        deque = self.make()
        with self.assertRaises(DequeError) as caught:
            deque.peek_front()
        self.assertEqual(str(caught.exception), "peek_front on an empty deque.")

    def test_peek_back_underflow_message(self) -> None:
        deque = self.make()
        with self.assertRaises(DequeError) as caught:
            deque.peek_back()
        self.assertEqual(str(caught.exception), "peek_back on an empty deque.")

    def test_clear_empties_and_allows_reuse(self) -> None:
        deque = self.make()
        for value in ["a", "b", "c"]:
            deque.push_back(value)
        deque.clear()
        self.assertEqual(deque.size, 0)
        self.assertTrue(deque.is_empty())
        self.assertEqual(deque.values(), [])
        deque.push_front("x")
        self.assertEqual(deque.values(), ["x"])

    def test_clear_on_empty_is_harmless(self) -> None:
        deque = self.make()
        deque.clear()
        self.assertEqual(deque.size, 0)

    def test_capacity_limit_on_push_back(self) -> None:
        deque = self.make(limit=2)
        deque.push_back("a")
        deque.push_back("b")
        with self.assertRaises(DequeError) as caught:
            deque.push_back("c")
        self.assertEqual(str(caught.exception), "push_back exceeds the capacity of 2.")

    def test_capacity_limit_on_push_front(self) -> None:
        deque = self.make(limit=1)
        deque.push_front("a")
        with self.assertRaises(DequeError) as caught:
            deque.push_front("b")
        self.assertEqual(str(caught.exception), "push_front exceeds the capacity of 1.")
        self.assertEqual(deque.values(), ["a"])

    def test_capacity_freed_by_pop_allows_push(self) -> None:
        deque = self.make(limit=2)
        deque.push_back("a")
        deque.push_back("b")
        deque.pop_front()
        deque.push_back("c")
        self.assertEqual(deque.values(), ["b", "c"])

    def test_many_push_pop_cycles(self) -> None:
        deque = self.make()
        for round_number in range(40):
            deque.push_back(f"b{round_number}")
            deque.push_front(f"f{round_number}")
            deque.pop_front()
            deque.pop_back()
        self.assertTrue(deque.is_empty())

    def test_korean_and_emoji_values(self) -> None:
        deque = self.make()
        deque.push_back("안녕")
        deque.push_front("👋")
        self.assertEqual(deque.values(), ["👋", "안녕"])
        self.assertEqual(deque.pop_back(), "안녕")

    def test_limit_exposed(self) -> None:
        self.assertIsNone(self.make().limit)
        self.assertEqual(self.make(limit=3).limit, 3)

    def test_reallocations_starts_at_zero(self) -> None:
        self.assertEqual(self.make().reallocations, 0)


class ArrayDequeTests(BackendContract, unittest.TestCase):
    def make(self, limit=None):
        return ArrayDeque(limit)

    def test_backend_name(self) -> None:
        self.assertEqual(ArrayDeque().backend_name, "array")

    def test_initial_capacity_default(self) -> None:
        self.assertEqual(ArrayDeque().capacity, INITIAL_CAPACITY)

    def test_initial_capacity_bounded_by_limit(self) -> None:
        self.assertEqual(ArrayDeque(limit=3).capacity, 3)
        self.assertEqual(ArrayDeque(limit=20).capacity, 8)

    def test_nodes_is_none(self) -> None:
        self.assertIsNone(ArrayDeque().nodes)

    def test_grows_by_doubling(self) -> None:
        deque = ArrayDeque()
        for index in range(8):
            deque.push_back(str(index))
        self.assertEqual(deque.reallocations, 0)
        deque.push_back("8")
        self.assertEqual(deque.capacity, 16)
        self.assertEqual(deque.reallocations, 1)
        self.assertEqual(deque.values(), [str(i) for i in range(9)])

    def test_growth_preserves_order_after_rotation(self) -> None:
        deque = ArrayDeque()
        deque.push_back("a")
        deque.push_back("b")
        deque.push_front("z")
        deque.pop_front()
        for index in range(10):
            deque.push_back(f"n{index}")
        self.assertEqual(
            deque.values(), ["a", "b"] + [f"n{i}" for i in range(10)]
        )

    def test_growth_clamped_to_limit(self) -> None:
        deque = ArrayDeque(limit=10)
        for index in range(8):
            deque.push_back(str(index))
        self.assertEqual(deque.capacity, 8)
        deque.push_back("8")
        self.assertEqual(deque.capacity, 10)
        self.assertEqual(deque.reallocations, 1)
        deque.push_back("9")
        with self.assertRaises(DequeError):
            deque.push_back("10")
        self.assertEqual(deque.reallocations, 1)

    def test_ring_wraps_around_without_growth(self) -> None:
        deque = ArrayDeque()
        for _ in range(20):
            deque.push_front("x")
            deque.pop_back()
        self.assertEqual(deque.reallocations, 0)
        self.assertEqual(deque.capacity, 8)
        self.assertEqual(deque.size, 0)

    def test_push_front_wrap_index(self) -> None:
        deque = ArrayDeque()
        for index in range(8):
            deque.push_back(str(index))
        deque.pop_front()
        deque.push_front("new")
        self.assertEqual(deque.values(), ["new"] + [str(i) for i in range(1, 8)])

    def test_capacity_unchanged_after_clear(self) -> None:
        deque = ArrayDeque()
        for index in range(9):
            deque.push_back(str(index))
        deque.clear()
        self.assertEqual(deque.capacity, 16)
        self.assertEqual(deque.reallocations, 1)

    def test_make_deque_returns_array(self) -> None:
        self.assertIsInstance(make_deque("array"), ArrayDeque)

    def test_make_deque_rejects_unknown_backend(self) -> None:
        with self.assertRaises(ValueError):
            make_deque("stack")


class LinkedDequeTests(BackendContract, unittest.TestCase):
    def make(self, limit=None):
        return LinkedDeque(limit)

    def test_backend_name(self) -> None:
        self.assertEqual(LinkedDeque().backend_name, "list")

    def test_capacity_is_none(self) -> None:
        self.assertIsNone(LinkedDeque().capacity)

    def test_nodes_follow_size(self) -> None:
        deque = LinkedDeque()
        self.assertEqual(deque.nodes, 0)
        deque.push_back("a")
        deque.push_front("b")
        self.assertEqual(deque.nodes, 2)
        deque.pop_front()
        self.assertEqual(deque.nodes, 1)
        deque.clear()
        self.assertEqual(deque.nodes, 0)

    def test_get_works_from_both_ends(self) -> None:
        deque = LinkedDeque()
        for index in range(10):
            deque.push_back(str(index))
            self.assertEqual(deque.get(index), str(index))
        self.assertEqual(deque.get(2), "2")
        self.assertEqual(deque.get(8), "8")

    def test_never_reallocates(self) -> None:
        deque = LinkedDeque()
        for index in range(100):
            deque.push_back(str(index))
        self.assertEqual(deque.reallocations, 0)
        self.assertEqual(deque.size, 100)

    def test_make_deque_returns_linked(self) -> None:
        self.assertIsInstance(make_deque("list"), LinkedDeque)
