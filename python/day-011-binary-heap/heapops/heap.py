"""Binary heap (priority queue) built from scratch: min-heap and max-heap.

The heap is an **array-backed complete binary tree**: index ``i`` has parent
``(i - 1) // 2`` and children ``2 * i + 1`` and ``2 * i + 2``. No library
heap is used; the backing array is a plain list of capacity slots, and every
move is an explicit parent/child comparison and swap.

Elements are ``(key, value, seq)`` entries. ``seq`` is a strictly increasing
insertion sequence number, so entries never compare equal and the heap has a
strict total priority order:

* ``min`` variant: a precedes b when ``a.key < b.key``, or when the keys are
  equal and ``a.seq < b.seq`` (earlier insertion first, FIFO);
* ``max`` variant: a precedes b when ``a.key > b.key``, or when the keys are
  equal and ``a.seq < b.seq`` (still FIFO for ties).

The arrow of the key comparison is the only thing the variant changes; the
tie-break is FIFO in both. Keys are ordered by **Unicode code point** (Python
``str`` order; Java compares code points explicitly; C compares UTF-8 bytes,
which preserve code-point order).

Heap property: for every ``i > 0``, ``entries[parent(i)]`` precedes
``entries[i]``. The heap is repaired with two routines:

* **sift up** (``push``, and the upward branch of an arbitrary delete): swap
  the element with its parent while it precedes the parent.
* **sift down** (``pop``, the downward branch of an arbitrary delete, the
  bottom-up Floyd build and heapsort): among a node's existing children pick
  the one that precedes the other (left wins a tie only when the right child
  does not precede it), and swap it up while the better child precedes the
  node.

Counter rules, written down so all three implementations agree:

* ``comparisons`` — every key comparison: one per element examined by
  ``contains`` / ``delete`` search (array order, stopping at the first match),
  one per priority comparison between two entries made by ``_precedes``
  (an equal-key comparison that falls through to ``seq`` still counts once).
* ``swaps`` — every exchange of two array slots (a sift step, the root/last
  swap of ``pop``, the hole/last swap of ``delete``, and the root/last swap
  of each heapsort step in ``sort``).
* ``sift_ups`` / ``sift_downs`` — number of sift routines run. A sift counts
  even when it stops immediately. A repair after an arbitrary delete first
  tries to move up (one ``sift_ups``) and only when the element does not
  precede its parent runs ``sift_down`` (one ``sift_downs``).
* ``reallocations`` — number of times the backing array grew. Capacity starts
  at 0; the first growth allocates 8 slots and later growth doubles until the
  needed size fits, so capacity is always 0 or a power of two at least 8.
  ``clear`` keeps the capacity.
"""

from __future__ import annotations

from typing import List, Optional, Sequence, Tuple

from .errors import HeapError

#: The two heap variants accepted by ``--variant``.
VARIANTS = ("min", "max")

#: Slots allocated by the first growth of an empty heap.
INITIAL_CAPACITY = 8


def compare_keys(left: str, right: str) -> int:
    """Compares two keys in Unicode code-point order: -1, 0 or 1."""
    if left < right:
        return -1
    if left > right:
        return 1
    return 0


class Entry:
    """One element of the heap: a key, a value and its insertion sequence."""

    __slots__ = ("key", "value", "seq")

    def __init__(self, key: str, value: str, seq: int) -> None:
        self.key = key
        self.value = value
        self.seq = seq

    def label(self) -> str:
        """The ``key=value`` text used by ``pop``, ``peek``, ``sort`` and ``dump``."""
        return f"{self.key}={self.value}"


class BinaryHeap:
    """An array-backed min-heap or max-heap priority queue."""

    def __init__(self, variant: str = "min") -> None:
        if variant not in VARIANTS:
            raise ValueError(f"unknown variant '{variant}'")
        self.variant = variant
        self._slots: List[Optional[Entry]] = []
        self.size = 0
        self.next_seq = 1
        self.comparisons = 0
        self.swaps = 0
        self.sift_ups = 0
        self.sift_downs = 0
        self.reallocations = 0

    # -- storage -------------------------------------------------------------

    @property
    def capacity(self) -> int:
        """Number of slots the backing array has allocated."""
        return len(self._slots)

    def _ensure(self, needed: int) -> None:
        """Grows the backing array so it can hold *needed* entries."""
        if needed <= len(self._slots):
            return
        new_capacity = len(self._slots) if self._slots else 0
        if new_capacity == 0:
            new_capacity = INITIAL_CAPACITY
        while new_capacity < needed:
            new_capacity *= 2
        self._slots.extend([None] * (new_capacity - len(self._slots)))
        self.reallocations += 1

    def _swap(self, left: int, right: int) -> None:
        """Exchanges two array slots, counting one swap."""
        slots = self._slots
        slots[left], slots[right] = slots[right], slots[left]
        self.swaps += 1

    # -- priority order ------------------------------------------------------

    def _precedes(self, a: Entry, b: Entry) -> bool:
        """Whether *a* has higher priority than *b* (counts one comparison)."""
        self.comparisons += 1
        if a.key != b.key:
            if self.variant == "min":
                return a.key < b.key
            return a.key > b.key
        return a.seq < b.seq

    # -- sifting -------------------------------------------------------------

    def _sift_up(self, index: int) -> None:
        """Moves the entry at *index* up while it precedes its parent."""
        self.sift_ups += 1
        slots = self._slots
        while index > 0:
            parent = (index - 1) // 2
            a = slots[index]
            b = slots[parent]
            assert a is not None and b is not None
            if not self._precedes(a, b):
                return
            self._swap(index, parent)
            index = parent

    def _sift_down_on(self, arr: List[Optional[Entry]], index: int, count: int) -> None:
        """Sifts ``arr[index]`` down inside the heap prefix ``arr[:count]``."""
        self.sift_downs += 1
        while True:
            left = 2 * index + 1
            if left >= count:
                return
            right = left + 1
            best = left
            if right < count:
                right_entry = arr[right]
                left_entry = arr[left]
                assert right_entry is not None and left_entry is not None
                if self._precedes(right_entry, left_entry):
                    best = right
            current = arr[index]
            best_entry = arr[best]
            assert current is not None and best_entry is not None
            if self._precedes(best_entry, current):
                arr[index], arr[best] = arr[best], arr[index]
                self.swaps += 1
                index = best
            else:
                return

    def _sift_down(self, index: int, count: int) -> None:
        self._sift_down_on(self._slots, index, count)

    def _repair(self, index: int) -> None:
        """Repairs the heap after the entry at *index* was replaced."""
        slots = self._slots
        if index > 0:
            self.sift_ups += 1
            parent = (index - 1) // 2
            entry = slots[index]
            above = slots[parent]
            assert entry is not None and above is not None
            if self._precedes(entry, above):
                self._swap(index, parent)
                index = parent
                while index > 0:
                    parent = (index - 1) // 2
                    entry = slots[index]
                    above = slots[parent]
                    assert entry is not None and above is not None
                    if not self._precedes(entry, above):
                        break
                    self._swap(index, parent)
                    index = parent
                return
        self._sift_down(index, self.size)

    # -- operations ----------------------------------------------------------

    def push(self, key: str, value: str) -> None:
        """Inserts a new entry with the next sequence number and sifts it up."""
        self._ensure(self.size + 1)
        entry = Entry(key, value, self.next_seq)
        self.next_seq += 1
        self._slots[self.size] = entry
        self.size += 1
        self._sift_up(self.size - 1)

    def pop(self) -> Entry:
        """Removes and returns the top entry; raises :class:`HeapError` when empty."""
        if self.size == 0:
            raise HeapError("heap is empty.")
        top = self._slots[0]
        assert top is not None
        if self.size == 1:
            self._slots[0] = None
            self.size = 0
        else:
            self._swap(0, self.size - 1)
            self._slots[self.size - 1] = None
            self.size -= 1
            self._sift_down(0, self.size)
        return top

    def peek(self) -> Entry:
        """Returns the top entry without removing it."""
        if self.size == 0:
            raise HeapError("heap is empty.")
        top = self._slots[0]
        assert top is not None
        return top

    def contains(self, key: str) -> bool:
        """Whether any entry has *key* (linear scan in array order)."""
        slots = self._slots
        for index in range(self.size):
            self.comparisons += 1
            entry = slots[index]
            assert entry is not None
            if entry.key == key:
                return True
        return False

    def delete(self, key: str) -> None:
        """Removes the first entry with *key* in array order and repairs the heap."""
        slots = self._slots
        for index in range(self.size):
            self.comparisons += 1
            entry = slots[index]
            assert entry is not None
            if entry.key == key:
                self._remove_at(index)
                return
        raise HeapError(f"key '{key}' not found.")

    def _remove_at(self, index: int) -> None:
        """Removes the entry at *index* by swapping it with the last slot."""
        last = self.size - 1
        if index == last:
            self._slots[last] = None
            self.size -= 1
            return
        self._swap(index, last)
        self._slots[last] = None
        self.size -= 1
        self._repair(index)

    def clear(self) -> None:
        """Removes every entry; capacity and statistics are kept."""
        for index in range(self.size):
            self._slots[index] = None
        self.size = 0

    def build(self, pairs: Sequence[Tuple[str, str]]) -> None:
        """Replaces the contents with *pairs* and runs bottom-up Floyd heapify."""
        count = len(pairs)
        self._ensure(count)
        for index in range(self.size):
            self._slots[index] = None
        entries: List[Entry] = []
        for key, value in pairs:
            entries.append(Entry(key, value, self.next_seq))
            self.next_seq += 1
        for index, entry in enumerate(entries):
            self._slots[index] = entry
        self.size = count
        for index in range(count // 2 - 1, -1, -1):
            self._sift_down(index, count)

    def sort_lines(self) -> List[str]:
        """Non-destructive heapsort: ``key=value`` lines in extraction order."""
        count = self.size
        if count == 0:
            return []
        copy: List[Optional[Entry]] = list(self._slots[:count])
        for end in range(count - 1, 0, -1):
            copy[0], copy[end] = copy[end], copy[0]
            self.swaps += 1
            self._sift_down_on(copy, 0, end)
        result: List[str] = []
        for index in range(count - 1, -1, -1):
            entry = copy[index]
            assert entry is not None
            result.append(entry.label())
        return result

    def entries(self) -> List[Tuple[str, str]]:
        """The current entries as ``(key, value)`` pairs in array order."""
        result: List[Tuple[str, str]] = []
        for index in range(self.size):
            entry = self._slots[index]
            assert entry is not None
            result.append((entry.key, entry.value))
        return result

    def dump_lines(self) -> List[str]:
        """Pre-order tree lines: ``<indent><index>: <key>=<value>``.

        The indent is two spaces per depth, so the shape of the complete
        binary tree is visible next to each entry's array index.
        """
        lines: List[str] = []
        if self.size == 0:
            return lines
        stack: List[Tuple[int, int]] = [(0, 0)]
        while stack:
            index, depth = stack.pop()
            entry = self._slots[index]
            assert entry is not None
            lines.append("  " * depth + f"{index}: {entry.label()}")
            right = 2 * index + 2
            left = 2 * index + 1
            if right < self.size:
                stack.append((right, depth + 1))
            if left < self.size:
                stack.append((left, depth + 1))
        return lines


def make_heap(variant: str = "min") -> BinaryHeap:
    """Creates the heap for ``min`` or ``max``."""
    if variant not in VARIANTS:
        raise ValueError(f"unknown variant '{variant}'")
    return BinaryHeap(variant)
