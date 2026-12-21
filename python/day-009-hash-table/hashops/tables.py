"""The two hash table strategies, built from scratch.

Both classes expose the same interface and count the same statistics, so the
engine and the reports do not care which one is in use:

* :class:`ChainingTable` — separate chaining. An array of buckets, each a
  singly linked list of nodes; a new node is prepended to the head of its
  bucket. Lookups walk the chain, so a probe is one node's key compared.
* :class:`ProbingTable` — open addressing with linear probing and
  tombstones. An array of slots, each EMPTY, OCCUPIED or TOMBSTONE. Deleting
  an entry writes a tombstone rather than emptying the slot, so lookups keep
  walking past it; the first EMPTY slot ends an unsuccessful search and an
  insertion reuses the first tombstone on its probe path. A probe is one slot
  examined.

Neither uses ``dict`` (or any other library hash map) as the table itself.
The hash function is FNV-1a 64-bit over the UTF-8 bytes of the key
(:mod:`hashops.hashing`) in both strategies, the capacity is always a power
of two, and the home index is ``hash & (capacity - 1)``.

Resizing (load factor three quarters):
  * chaining — before a new key is inserted, when
    ``(size + 1) * 4 > capacity * 3`` the capacity doubles and every node is
    rehashed, scanning the old buckets in ascending order and each chain from
    head to tail, prepending each node to its new bucket.
  * probing — ``used`` counts occupied slots and tombstones; before a new key
    is inserted, when ``(used + 1) * 4 > capacity * 3`` the capacity doubles
    and the occupied entries are rehashed by linear probing in ascending old
    slot order, dropping the tombstones. Counting tombstones keeps at least a
    quarter of the slots EMPTY, so every lookup terminates.
  * Rehashing never adds to the probe or collision counters; it is counted in
    ``resizes``. The capacity stops at 1,048,576 buckets: a new key that
    would need to grow past it fails with a :class:`TableError`.

Collisions: a new key's put counts one collision when its home bucket holds
at least one node (chaining) or its home slot is OCCUPIED (probing) at the
moment the key is inserted, after any resize.

Statistics (identical field names in both strategies):
  * ``probes`` — total nodes/slots examined by put, get, has and delete; a
    chaining probe on an empty bucket is 0, a probing probe on an empty home
    slot is 1 (the examined slot).
  * ``max_chain`` — chaining only: the longest bucket chain ever reached.
  * ``max_probe`` — probing only: the largest probe count of any single
    search (a put that resized and searched again records both searches).
  * ``tombstones`` — probing only: tombstones currently in the table.
  * ``buckets_used`` — buckets with at least one node (chaining) or occupied
    slots (probing).
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import TableError
from .hashing import fnv1a_64

#: Capacity of a new table when ``--capacity`` is not given.
INITIAL_CAPACITY = 8

#: Smallest accepted initial capacity.
MIN_CAPACITY = 4

#: Largest accepted capacity: buckets stop doubling here.
MAX_CAPACITY = 1_048_576

#: Message when a new key would need to grow past :data:`MAX_CAPACITY`.
MAX_CAPACITY_MESSAGE = (
    f"table exceeds the maximum capacity of {MAX_CAPACITY}."
)

#: Slot states of the open-addressing table.
_EMPTY = 0
_OCCUPIED = 1
_TOMBSTONE = 2


def is_power_of_two(value: int) -> bool:
    """Whether *value* is a power of two in the accepted range."""
    return (
        MIN_CAPACITY <= value <= MAX_CAPACITY and (value & (value - 1)) == 0
    )


class _Node:
    """One cell of a chaining bucket's singly linked list."""

    __slots__ = ("key", "value", "hash", "next")

    def __init__(
        self,
        key: str,
        value: str,
        hash_value: int,
        following: Optional[_Node],
    ) -> None:
        self.key = key
        self.value = value
        self.hash = hash_value
        self.next = following


class ChainingTable:
    """A hash table with separate chaining (buckets of linked nodes)."""

    strategy_name = "chaining"

    def __init__(self, initial_capacity: int = INITIAL_CAPACITY) -> None:
        self._capacity = initial_capacity
        self._buckets: List[Optional[_Node]] = [None] * initial_capacity
        self._size = 0
        self.resizes = 0
        self.collisions = 0
        self.probes = 0
        self.max_chain = 0

    @property
    def capacity(self) -> int:
        return self._capacity

    @property
    def size(self) -> int:
        return self._size

    @property
    def tombstones(self) -> Optional[int]:
        return None

    @property
    def max_probe(self) -> Optional[int]:
        return None

    @property
    def buckets_used(self) -> int:
        return sum(1 for node in self._buckets if node is not None)

    def _index_for(self, hash_value: int) -> int:
        return hash_value & (self._capacity - 1)

    @staticmethod
    def _chain_length(node: Optional[_Node]) -> int:
        length = 0
        while node is not None:
            length += 1
            node = node.next
        return length

    def _grow(self) -> None:
        new_capacity = self._capacity * 2
        buckets: List[Optional[_Node]] = [None] * new_capacity
        for index in range(self._capacity):
            node = self._buckets[index]
            while node is not None:
                following = node.next
                target = node.hash & (new_capacity - 1)
                node.next = buckets[target]
                buckets[target] = node
                node = following
        self._buckets = buckets
        self._capacity = new_capacity
        self.resizes += 1
        for node in buckets:
            length = self._chain_length(node)
            if length > self.max_chain:
                self.max_chain = length

    def put(self, key: str, value: str) -> bool:
        """Inserts or updates *key*; returns True when it replaced a value."""
        hash_value = fnv1a_64(key)
        index = self._index_for(hash_value)
        examined = 0
        node = self._buckets[index]
        while node is not None:
            examined += 1
            if node.key == key:
                self.probes += examined
                node.value = value
                return True
            node = node.next
        self.probes += examined
        if (self._size + 1) * 4 > self._capacity * 3:
            if self._capacity >= MAX_CAPACITY:
                raise TableError(MAX_CAPACITY_MESSAGE)
            self._grow()
            index = self._index_for(hash_value)
        if self._buckets[index] is not None:
            self.collisions += 1
        self._buckets[index] = _Node(key, value, hash_value, self._buckets[index])
        self._size += 1
        length = self._chain_length(self._buckets[index])
        if length > self.max_chain:
            self.max_chain = length
        return False

    def get(self, key: str) -> str:
        """Returns the value stored under *key*, or raises :class:`TableError`."""
        hash_value = fnv1a_64(key)
        index = self._index_for(hash_value)
        examined = 0
        node = self._buckets[index]
        while node is not None:
            examined += 1
            if node.key == key:
                self.probes += examined
                return node.value
            node = node.next
        self.probes += examined
        raise TableError(f"key '{key}' not found.")

    def has(self, key: str) -> bool:
        """Whether *key* is in the table."""
        hash_value = fnv1a_64(key)
        index = self._index_for(hash_value)
        examined = 0
        node = self._buckets[index]
        while node is not None:
            examined += 1
            if node.key == key:
                self.probes += examined
                return True
            node = node.next
        self.probes += examined
        return False

    def delete(self, key: str) -> None:
        """Removes *key*, or raises :class:`TableError` when it is missing."""
        hash_value = fnv1a_64(key)
        index = self._index_for(hash_value)
        examined = 0
        previous: Optional[_Node] = None
        node = self._buckets[index]
        while node is not None:
            examined += 1
            if node.key == key:
                self.probes += examined
                if previous is None:
                    self._buckets[index] = node.next
                else:
                    previous.next = node.next
                node.next = None
                self._size -= 1
                return
            previous = node
            node = node.next
        self.probes += examined
        raise TableError(f"key '{key}' not found.")

    def clear(self) -> None:
        """Removes every entry, keeping the current capacity."""
        self._buckets = [None] * self._capacity
        self._size = 0

    def entries_sorted(self) -> List[Tuple[str, str]]:
        """All entries sorted by key in Unicode code-point order."""
        entries: List[Tuple[str, str]] = []
        for node in self._buckets:
            while node is not None:
                entries.append((node.key, node.value))
                node = node.next
        entries.sort(key=lambda entry: entry[0])
        return entries

    def dump_lines(self) -> List[str]:
        """One line per non-empty bucket: ``index: k=v -> k=v``."""
        lines: List[str] = []
        for index, node in enumerate(self._buckets):
            if node is None:
                continue
            parts: List[str] = []
            while node is not None:
                parts.append(f"{node.key}={node.value}")
                node = node.next
            lines.append(f"{index}: " + " -> ".join(parts))
        return lines

    def load_thousandths(self) -> int:
        """The load factor (size / capacity) in thousandths, half up."""
        return (self._size * 1000 + self._capacity // 2) // self._capacity


class ProbingTable:
    """A hash table with linear probing and tombstone deletion."""

    strategy_name = "probing"

    def __init__(self, initial_capacity: int = INITIAL_CAPACITY) -> None:
        self._capacity = initial_capacity
        self._states = bytearray(initial_capacity)
        self._keys: List[Optional[str]] = [None] * initial_capacity
        self._values: List[Optional[str]] = [None] * initial_capacity
        self._hashes: List[int] = [0] * initial_capacity
        self._size = 0
        self._used = 0
        self._tombstones = 0
        self.resizes = 0
        self.collisions = 0
        self.probes = 0
        self.max_probe = 0

    @property
    def capacity(self) -> int:
        return self._capacity

    @property
    def size(self) -> int:
        return self._size

    @property
    def tombstones(self) -> Optional[int]:
        return self._tombstones

    @property
    def max_chain(self) -> Optional[int]:
        return None

    @property
    def buckets_used(self) -> int:
        return self._size

    def _index_for(self, hash_value: int) -> int:
        return hash_value & (self._capacity - 1)

    def _search(self, key: str, hash_value: int) -> Tuple[bool, int, int]:
        """Probes for *key*.

        Returns ``(found, index, probe_count)``. When *key* is not found,
        *index* is the slot to insert into: the first tombstone on the probe
        path, or the empty slot where probing stopped.
        """
        mask = self._capacity - 1
        index = hash_value & mask
        probe_count = 0
        first_tombstone = -1
        for _ in range(self._capacity):
            probe_count += 1
            state = self._states[index]
            if state == _EMPTY:
                target = first_tombstone if first_tombstone >= 0 else index
                return False, target, probe_count
            if state == _TOMBSTONE:
                if first_tombstone < 0:
                    first_tombstone = index
            elif self._keys[index] == key:
                return True, index, probe_count
            index = (index + 1) & mask
        # Unreachable while the load invariant keeps EMPTY slots present.
        target = first_tombstone if first_tombstone >= 0 else -1
        return False, target, probe_count

    def _record_probes(self, probe_count: int) -> None:
        self.probes += probe_count
        if probe_count > self.max_probe:
            self.max_probe = probe_count

    def _grow(self) -> None:
        new_capacity = self._capacity * 2
        new_states = bytearray(new_capacity)
        new_keys: List[Optional[str]] = [None] * new_capacity
        new_values: List[Optional[str]] = [None] * new_capacity
        new_hashes: List[int] = [0] * new_capacity
        mask = new_capacity - 1
        for index in range(self._capacity):
            if self._states[index] != _OCCUPIED:
                continue
            hash_value = self._hashes[index]
            target = hash_value & mask
            while new_states[target] == _OCCUPIED:
                target = (target + 1) & mask
            new_states[target] = _OCCUPIED
            new_keys[target] = self._keys[index]
            new_values[target] = self._values[index]
            new_hashes[target] = hash_value
        self._capacity = new_capacity
        self._states = new_states
        self._keys = new_keys
        self._values = new_values
        self._hashes = new_hashes
        self._used = self._size
        self._tombstones = 0
        self.resizes += 1

    def put(self, key: str, value: str) -> bool:
        """Inserts or updates *key*; returns True when it replaced a value."""
        hash_value = fnv1a_64(key)
        found, index, probe_count = self._search(key, hash_value)
        self._record_probes(probe_count)
        if found:
            self._values[index] = value
            return True
        if (self._used + 1) * 4 > self._capacity * 3:
            if self._capacity >= MAX_CAPACITY:
                raise TableError(MAX_CAPACITY_MESSAGE)
            self._grow()
            found, index, probe_count = self._search(key, hash_value)
            self._record_probes(probe_count)
        home = self._index_for(hash_value)
        if self._states[home] == _OCCUPIED:
            self.collisions += 1
        if self._states[index] == _TOMBSTONE:
            self._tombstones -= 1
        else:
            self._used += 1
        self._states[index] = _OCCUPIED
        self._keys[index] = key
        self._values[index] = value
        self._hashes[index] = hash_value
        self._size += 1
        return False

    def get(self, key: str) -> str:
        """Returns the value stored under *key*, or raises :class:`TableError`."""
        hash_value = fnv1a_64(key)
        found, index, probe_count = self._search(key, hash_value)
        self._record_probes(probe_count)
        if not found:
            raise TableError(f"key '{key}' not found.")
        value = self._values[index]
        assert value is not None
        return value

    def has(self, key: str) -> bool:
        """Whether *key* is in the table."""
        hash_value = fnv1a_64(key)
        found, _, probe_count = self._search(key, hash_value)
        self._record_probes(probe_count)
        return found

    def delete(self, key: str) -> None:
        """Removes *key* by leaving a tombstone, or raises :class:`TableError`."""
        hash_value = fnv1a_64(key)
        found, index, probe_count = self._search(key, hash_value)
        self._record_probes(probe_count)
        if not found:
            raise TableError(f"key '{key}' not found.")
        self._states[index] = _TOMBSTONE
        self._keys[index] = None
        self._values[index] = None
        self._hashes[index] = 0
        self._tombstones += 1
        self._size -= 1

    def clear(self) -> None:
        """Removes every entry and tombstone, keeping the current capacity."""
        self._states = bytearray(self._capacity)
        self._keys = [None] * self._capacity
        self._values = [None] * self._capacity
        self._hashes = [0] * self._capacity
        self._size = 0
        self._used = 0
        self._tombstones = 0

    def entries_sorted(self) -> List[Tuple[str, str]]:
        """All occupied entries sorted by key in Unicode code-point order."""
        entries: List[Tuple[str, str]] = []
        for index in range(self._capacity):
            if self._states[index] != _OCCUPIED:
                continue
            key = self._keys[index]
            value = self._values[index]
            assert key is not None and value is not None
            entries.append((key, value))
        entries.sort(key=lambda entry: entry[0])
        return entries

    def dump_lines(self) -> List[str]:
        """Occupied slots and tombstones in slot order: ``index: k=v``."""
        lines: List[str] = []
        for index in range(self._capacity):
            state = self._states[index]
            if state == _OCCUPIED:
                lines.append(f"{index}: {self._keys[index]}={self._values[index]}")
            elif state == _TOMBSTONE:
                lines.append(f"{index}: <tombstone>")
        return lines

    def load_thousandths(self) -> int:
        """The load factor (size / capacity) in thousandths, half up."""
        return (self._size * 1000 + self._capacity // 2) // self._capacity


def make_table(strategy: str, initial_capacity: Optional[int] = None):
    """Creates the table for ``chaining`` or ``probing``."""
    capacity = INITIAL_CAPACITY if initial_capacity is None else initial_capacity
    if strategy == "chaining":
        return ChainingTable(capacity)
    if strategy == "probing":
        return ProbingTable(capacity)
    raise ValueError(f"unknown strategy '{strategy}'")
