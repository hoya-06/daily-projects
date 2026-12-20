"""The two deque backends, built from scratch.

Both classes expose the same small interface and the same observable
behaviour, so the engine, the reports and the tests do not care which one is
in use:

* :class:`ArrayDeque` — a growable circular array (ring buffer). Elements live
  in a fixed list of slots; ``head`` is the slot of the front element and the
  element at logical position ``i`` sits at ``(head + i) % capacity``. Every
  operation is O(1) amortised, growth copies the elements into a new list and
  doubles the capacity (or clamps it to the capacity limit).
* :class:`LinkedDeque` — a doubly linked list of nodes with ``head`` and
  ``tail`` pointers. Every operation at either end is O(1) and a node is
  allocated on each push and released on each pop; nothing is ever
  reallocated as a block.

Neither uses ``collections.deque`` (or any other library container) as the
deque itself.
"""

from __future__ import annotations

from typing import List, Optional

from .errors import DequeError

#: Capacity of a new array deque before it grows, and the smallest step.
INITIAL_CAPACITY = 8


class ArrayDeque:
    """A deque over a growable circular array (ring buffer)."""

    backend_name = "array"

    def __init__(self, limit: Optional[int] = None) -> None:
        self._limit = limit
        self._capacity = (
            INITIAL_CAPACITY if limit is None else min(INITIAL_CAPACITY, limit)
        )
        self._slots: List[Optional[str]] = [None] * self._capacity
        self._head = 0
        self._size = 0
        self.reallocations = 0

    @property
    def size(self) -> int:
        return self._size

    @property
    def capacity(self) -> Optional[int]:
        return self._capacity

    @property
    def nodes(self) -> Optional[int]:
        return None

    @property
    def limit(self) -> Optional[int]:
        return self._limit

    def is_empty(self) -> bool:
        return self._size == 0

    def _ensure_room(self, command: str) -> None:
        if self._limit is not None and self._size == self._limit:
            raise DequeError(f"{command} exceeds the capacity of {self._limit}.")
        if self._size == self._capacity:
            self._grow()

    def _grow(self) -> None:
        if self._limit is None:
            new_capacity = self._capacity * 2
        else:
            new_capacity = min(self._capacity * 2, self._limit)
        slots: List[Optional[str]] = [None] * new_capacity
        for offset in range(self._size):
            slots[offset] = self._slots[(self._head + offset) % self._capacity]
        self._slots = slots
        self._head = 0
        self._capacity = new_capacity
        self.reallocations += 1

    def push_front(self, value: str) -> None:
        self._ensure_room("push_front")
        self._head = (self._head - 1) % self._capacity
        self._slots[self._head] = value
        self._size += 1

    def push_back(self, value: str) -> None:
        self._ensure_room("push_back")
        self._slots[(self._head + self._size) % self._capacity] = value
        self._size += 1

    def _require_element(self, command: str) -> None:
        if self._size == 0:
            raise DequeError(f"{command} on an empty deque.")

    def pop_front(self) -> str:
        self._require_element("pop_front")
        value = self._slots[self._head]
        self._slots[self._head] = None
        self._head = (self._head + 1) % self._capacity
        self._size -= 1
        assert value is not None
        return value

    def pop_back(self) -> str:
        self._require_element("pop_back")
        index = (self._head + self._size - 1) % self._capacity
        value = self._slots[index]
        self._slots[index] = None
        self._size -= 1
        assert value is not None
        return value

    def peek_front(self) -> str:
        self._require_element("peek_front")
        value = self._slots[self._head]
        assert value is not None
        return value

    def peek_back(self) -> str:
        self._require_element("peek_back")
        value = self._slots[(self._head + self._size - 1) % self._capacity]
        assert value is not None
        return value

    def get(self, index: int) -> str:
        if index >= self._size:
            raise DequeError(f"index {index} is out of range for size {self._size}.")
        value = self._slots[(self._head + index) % self._capacity]
        assert value is not None
        return value

    def clear(self) -> None:
        for offset in range(self._size):
            self._slots[(self._head + offset) % self._capacity] = None
        self._head = 0
        self._size = 0

    def values(self) -> List[str]:
        result: List[str] = []
        for offset in range(self._size):
            value = self._slots[(self._head + offset) % self._capacity]
            assert value is not None
            result.append(value)
        return result


class _Node:
    """One cell of the doubly linked list."""

    __slots__ = ("value", "prev", "next")

    def __init__(self, value: str) -> None:
        self.value = value
        self.prev: Optional[_Node] = None
        self.next: Optional[_Node] = None


class LinkedDeque:
    """A deque over a doubly linked list of nodes."""

    backend_name = "list"

    def __init__(self, limit: Optional[int] = None) -> None:
        self._limit = limit
        self._head: Optional[_Node] = None
        self._tail: Optional[_Node] = None
        self._size = 0
        self.reallocations = 0

    @property
    def size(self) -> int:
        return self._size

    @property
    def capacity(self) -> Optional[int]:
        return None

    @property
    def nodes(self) -> Optional[int]:
        return self._size

    @property
    def limit(self) -> Optional[int]:
        return self._limit

    def is_empty(self) -> bool:
        return self._size == 0

    def _ensure_room(self, command: str) -> None:
        if self._limit is not None and self._size == self._limit:
            raise DequeError(f"{command} exceeds the capacity of {self._limit}.")

    def push_front(self, value: str) -> None:
        self._ensure_room("push_front")
        node = _Node(value)
        node.next = self._head
        if self._head is not None:
            self._head.prev = node
        else:
            self._tail = node
        self._head = node
        self._size += 1

    def push_back(self, value: str) -> None:
        self._ensure_room("push_back")
        node = _Node(value)
        node.prev = self._tail
        if self._tail is not None:
            self._tail.next = node
        else:
            self._head = node
        self._tail = node
        self._size += 1

    def _require_element(self, command: str) -> None:
        if self._size == 0:
            raise DequeError(f"{command} on an empty deque.")

    def pop_front(self) -> str:
        self._require_element("pop_front")
        assert self._head is not None
        node = self._head
        self._head = node.next
        if self._head is not None:
            self._head.prev = None
        else:
            self._tail = None
        node.next = None
        self._size -= 1
        return node.value

    def pop_back(self) -> str:
        self._require_element("pop_back")
        assert self._tail is not None
        node = self._tail
        self._tail = node.prev
        if self._tail is not None:
            self._tail.next = None
        else:
            self._head = None
        node.prev = None
        self._size -= 1
        return node.value

    def peek_front(self) -> str:
        self._require_element("peek_front")
        assert self._head is not None
        return self._head.value

    def peek_back(self) -> str:
        self._require_element("peek_back")
        assert self._tail is not None
        return self._tail.value

    def get(self, index: int) -> str:
        if index >= self._size:
            raise DequeError(f"index {index} is out of range for size {self._size}.")
        node = self._node_at(index)
        return node.value

    def _node_at(self, index: int) -> _Node:
        # Walk from the nearer end: at most size // 2 steps either way.
        if index < self._size - 1 - index:
            node = self._head
            for _ in range(index):
                assert node is not None
                node = node.next
        else:
            node = self._tail
            for _ in range(self._size - 1 - index):
                assert node is not None
                node = node.prev
        assert node is not None
        return node

    def clear(self) -> None:
        node = self._head
        while node is not None:
            following = node.next
            node.prev = None
            node.next = None
            node = following
        self._head = None
        self._tail = None
        self._size = 0

    def values(self) -> List[str]:
        result: List[str] = []
        node = self._head
        while node is not None:
            result.append(node.value)
            node = node.next
        return result


def make_deque(backend: str, limit: Optional[int] = None):
    """Creates the backend named ``array`` or ``list``."""
    if backend == "array":
        return ArrayDeque(limit)
    if backend == "list":
        return LinkedDeque(limit)
    raise ValueError(f"unknown backend '{backend}'")
