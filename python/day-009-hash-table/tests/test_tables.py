"""Tests for FNV-1a hashing and the two hash table strategies."""

from __future__ import annotations

import unittest

from hashops.errors import TableError
from hashops.hashing import FNV_OFFSET_BASIS, fnv1a_64, format_hash
from hashops.tables import (
    ChainingTable,
    ProbingTable,
    is_power_of_two,
    make_table,
)


def keys_in_bucket(bucket: int, capacity: int, count: int):
    """Finds *count* distinct short keys whose home bucket is *bucket*."""
    found = []
    index = 0
    while len(found) < count:
        key = f"k{index}"
        if (fnv1a_64(key) & (capacity - 1)) == bucket:
            found.append(key)
        index += 1
    return found


class HashingTests(unittest.TestCase):
    def test_offset_basis_of_empty_key(self) -> None:
        self.assertEqual(fnv1a_64(""), FNV_OFFSET_BASIS)

    def test_known_vectors(self) -> None:
        self.assertEqual(fnv1a_64("a"), 0xAF63DC4C8601EC8C)
        self.assertEqual(fnv1a_64("b"), 0xAF63DF4C8601F1A5)
        self.assertEqual(fnv1a_64("foobar"), 0x85944171F73967E8)

    def test_korean_uses_utf8_bytes(self) -> None:
        self.assertEqual(format_hash(fnv1a_64("안녕")), "c350dc13bddecc69")

    def test_utf8_differs_from_code_points(self) -> None:
        # U+D55C encodes as EC 95 9C; hashing those bytes is not hashing 0xD55C.
        from hashops.hashing import FNV_PRIME

        value = FNV_OFFSET_BASIS
        for byte in "한".encode("utf-8"):
            value = ((value ^ byte) * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
        self.assertEqual(fnv1a_64("한"), value)

    def test_format_hash_zero_padding(self) -> None:
        self.assertEqual(format_hash(0), "0000000000000000")
        self.assertEqual(format_hash(0xABCDEF), "0000000000abcdef")
        self.assertEqual(format_hash(0xFFFFFFFFFFFFFFFF), "ffffffffffffffff")

    def test_format_hash_lowercase(self) -> None:
        self.assertEqual(format_hash(0xAF63DC4C8601EC8C), "af63dc4c8601ec8c")


class TableContract:
    """Behaviour both strategies must share, tested by subclassing."""

    def make(self, capacity: int = 8):
        raise NotImplementedError

    def test_new_table_is_empty(self) -> None:
        table = self.make()
        self.assertEqual(table.size, 0)
        self.assertEqual(table.capacity, 8)
        self.assertEqual(table.buckets_used, 0)
        self.assertEqual(table.entries_sorted(), [])
        self.assertEqual(table.dump_lines(), [])

    def test_put_new_key_returns_false(self) -> None:
        table = self.make()
        self.assertFalse(table.put("a", "1"))
        self.assertEqual(table.size, 1)

    def test_put_existing_key_returns_true_and_overwrites(self) -> None:
        table = self.make()
        table.put("a", "1")
        self.assertTrue(table.put("a", "2"))
        self.assertEqual(table.size, 1)
        self.assertEqual(table.get("a"), "2")
        self.assertEqual(table.entries_sorted(), [("a", "2")])

    def test_get_returns_value(self) -> None:
        table = self.make()
        table.put("name", "Ada")
        self.assertEqual(table.get("name"), "Ada")

    def test_get_missing_raises(self) -> None:
        table = self.make()
        with self.assertRaises(TableError) as context:
            table.get("nope")
        self.assertEqual(str(context.exception), "key 'nope' not found.")

    def test_has_true_and_false(self) -> None:
        table = self.make()
        table.put("a", "1")
        self.assertTrue(table.has("a"))
        self.assertFalse(table.has("b"))

    def test_delete_removes_entry(self) -> None:
        table = self.make()
        table.put("a", "1")
        table.delete("a")
        self.assertEqual(table.size, 0)
        self.assertFalse(table.has("a"))
        self.assertEqual(table.entries_sorted(), [])

    def test_delete_missing_raises(self) -> None:
        table = self.make()
        with self.assertRaises(TableError) as context:
            table.delete("ghost")
        self.assertEqual(str(context.exception), "key 'ghost' not found.")

    def test_clear_removes_everything_but_keeps_capacity(self) -> None:
        table = self.make(16)
        for index in range(5):
            table.put(f"k{index}", str(index))
        table.clear()
        self.assertEqual(table.size, 0)
        self.assertEqual(table.capacity, 16)
        self.assertEqual(table.entries_sorted(), [])
        self.assertFalse(table.has("k0"))
        table.put("after", "1")
        self.assertEqual(table.get("after"), "1")

    def test_entries_are_sorted_by_code_point(self) -> None:
        table = self.make(16)
        for key in ["b", "a", "\ufffd", "👋", "안", "A", "z", "é"]:
            table.put(key, key)
        self.assertEqual(
            [key for key, _ in table.entries_sorted()],
            ["A", "a", "b", "z", "é", "안", "\ufffd", "👋"],
        )

    def test_korean_emoji_and_specials_round_trip(self) -> None:
        table = self.make()
        values = {"안녕": "세상", "👋": "반가워", 'a"b': "c\\d", "#tag": "x=y"}
        for key, value in values.items():
            table.put(key, value)
        for key, value in values.items():
            self.assertEqual(table.get(key), value)
        self.assertEqual(table.size, len(values))

    def test_load_thousandths_rounds_half_up(self) -> None:
        table = self.make(8)
        self.assertEqual(table.load_thousandths(), 0)
        table.put("a", "1")
        self.assertEqual(table.load_thousandths(), 125)
        table.put("b", "2")
        table.put("c", "3")
        self.assertEqual(table.load_thousandths(), 375)
        sixteen = self.make(16)
        sixteen.put("a", "1")
        self.assertEqual(sixteen.load_thousandths(), 63)

    def test_initial_capacity_is_used(self) -> None:
        self.assertEqual(self.make(32).capacity, 32)

    def test_growth_doubles_capacity_at_three_quarters(self) -> None:
        table = self.make(4)
        table.put("a", "1")
        table.put("b", "2")
        table.put("c", "3")
        self.assertEqual(table.capacity, 4)
        self.assertEqual(table.resizes, 0)
        table.put("d", "4")
        self.assertEqual(table.capacity, 8)
        self.assertEqual(table.resizes, 1)
        self.assertEqual(table.size, 4)
        for key in ["a", "b", "c", "d"]:
            self.assertTrue(table.has(key))

    def test_second_growth_at_eight_entries(self) -> None:
        table = self.make(4)
        for index in range(6):
            table.put(f"k{index}", str(index))
        self.assertEqual(table.capacity, 8)
        self.assertEqual(table.resizes, 1)
        table.put("k6", "6")
        self.assertEqual(table.capacity, 16)
        self.assertEqual(table.resizes, 2)

    def test_overwrite_never_resizes(self) -> None:
        table = self.make(4)
        for index in range(3):
            table.put(f"k{index}", "v")
        table.put("k0", "w")
        self.assertEqual(table.capacity, 4)
        self.assertEqual(table.resizes, 0)
        self.assertEqual(table.get("k0"), "w")

    def test_many_entries_survive_growth(self) -> None:
        table = self.make(4)
        for index in range(100):
            table.put(f"key{index}", f"value{index}")
        self.assertEqual(table.size, 100)
        for index in range(100):
            self.assertEqual(table.get(f"key{index}"), f"value{index}")
        for index in range(0, 100, 2):
            table.delete(f"key{index}")
        self.assertEqual(table.size, 50)
        for index in range(1, 100, 2):
            self.assertEqual(table.get(f"key{index}"), f"value{index}")
        self.assertEqual(table.resizes, 6)

    def test_delete_then_reinsert(self) -> None:
        table = self.make()
        table.put("a", "1")
        table.delete("a")
        table.put("a", "2")
        self.assertEqual(table.get("a"), "2")
        self.assertEqual(table.size, 1)

    def test_collisions_counted_when_home_is_occupied(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(1, 4, 3)
        table.put(keys[0], "v0")
        self.assertEqual(table.collisions, 0)
        table.put(keys[1], "v1")
        self.assertEqual(table.collisions, 1)
        table.put(keys[2], "v2")
        self.assertEqual(table.collisions, 2)
        # Overwriting an existing key is not a new insertion.
        table.put(keys[1], "w1")
        self.assertEqual(table.collisions, 2)


class ChainingTableTests(TableContract, unittest.TestCase):
    def make(self, capacity: int = 8):
        return ChainingTable(capacity)

    def test_inapplicable_stats_are_none(self) -> None:
        table = self.make()
        self.assertIsNone(table.tombstones)
        self.assertIsNone(table.max_probe)

    def test_new_node_is_prepended(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(2, 4, 3)
        for index, key in enumerate(keys):
            table.put(key, str(index))
        self.assertEqual(table.max_chain, 3)
        self.assertEqual(table.buckets_used, 1)
        self.assertEqual(
            table.dump_lines(),
            [f"2: {keys[2]}=2 -> {keys[1]}=1 -> {keys[0]}=0"],
        )

    def test_probe_counts_nodes_compared(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(0, 4, 3)
        table.put(keys[0], "a")
        self.assertEqual(table.probes, 0)
        table.put(keys[1], "b")
        self.assertEqual(table.probes, 1)
        table.put(keys[2], "c")
        self.assertEqual(table.probes, 3)
        self.assertEqual(table.get(keys[2]), "c")
        self.assertEqual(table.probes, 4)
        self.assertEqual(table.get(keys[0]), "a")
        self.assertEqual(table.probes, 7)
        self.assertTrue(table.has(keys[1]))
        self.assertEqual(table.probes, 9)
        absent = keys_in_bucket(0, 4, 4)[3]
        self.assertFalse(table.has(absent))
        self.assertEqual(table.probes, 12)

    def test_delete_from_middle_of_chain(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(3, 4, 3)
        for index, key in enumerate(keys):
            table.put(key, str(index))
        table.delete(keys[1])
        self.assertEqual(table.max_chain, 3)
        self.assertEqual(table.size, 2)
        self.assertEqual(
            table.dump_lines(),
            [f"3: {keys[2]}=2 -> {keys[0]}=0"],
        )
        self.assertEqual(table.get(keys[0]), "0")
        self.assertEqual(table.get(keys[2]), "2")

    def test_delete_head_and_tail(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(2, 4, 2)
        table.put(keys[0], "a")
        table.put(keys[1], "b")
        table.delete(keys[1])
        self.assertEqual(table.dump_lines(), [f"2: {keys[0]}=a"])
        table.delete(keys[0])
        self.assertEqual(table.dump_lines(), [])
        self.assertEqual(table.buckets_used, 0)

    def test_max_chain_is_historical(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(0, 4, 3)
        for key in keys:
            table.put(key, "v")
        self.assertEqual(table.max_chain, 3)
        for key in keys:
            table.delete(key)
        table.clear()
        self.assertEqual(table.max_chain, 3)

    def test_rehash_moves_chains_in_order(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(1, 4, 3)
        for key in keys:
            table.put(key, key.upper())
        self.assertEqual(table.capacity, 4)
        # The fourth key triggers the first growth.
        fourth = None
        index = 0
        while fourth is None:
            candidate = f"z{index}"
            if (fnv1a_64(candidate) & 3) != 1:
                fourth = candidate
            index += 1
        table.put(fourth, fourth.upper())
        self.assertEqual(table.capacity, 8)
        self.assertEqual(table.resizes, 1)
        for key in keys + [fourth]:
            self.assertTrue(table.has(key))
        # Rehash walks the old bucket head-to-tail and prepends each node to
        # its new bucket, which reverses the old chain where nodes stay together.
        chains = {}
        for key in reversed(keys):
            chains.setdefault(fnv1a_64(key) & 7, []).insert(0, f"{key}={key.upper()}")
        chains.setdefault(fnv1a_64(fourth) & 7, []).insert(0, f"{fourth}={fourth.upper()}")
        expected = [
            f"{bucket}: " + " -> ".join(chains[bucket]) for bucket in sorted(chains)
        ]
        self.assertEqual(table.dump_lines(), expected)
        self.assertEqual(table.max_chain, 3)


class ProbingTableTests(TableContract, unittest.TestCase):
    def make(self, capacity: int = 8):
        return ProbingTable(capacity)

    def test_inapplicable_stats_are_none(self) -> None:
        table = self.make()
        self.assertIsNone(table.max_chain)

    def test_linear_probing_places_entries_in_successive_slots(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(1, 4, 3)
        for index, key in enumerate(keys):
            table.put(key, str(index))
        self.assertEqual(table.dump_lines(), [
            f"1: {keys[0]}=0",
            f"2: {keys[1]}=1",
            f"3: {keys[2]}=2",
        ])
        self.assertEqual(table.max_probe, 3)
        # 1 + 2 + 3 probes for the three puts.
        self.assertEqual(table.probes, 6)
        self.assertEqual(table.collisions, 2)
        self.assertEqual(table.buckets_used, 3)
        self.assertEqual(table.tombstones, 0)

    def test_probes_count_every_examined_slot(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(0, 4, 2)
        table.put(keys[0], "a")
        self.assertEqual(table.probes, 1)
        table.put(keys[1], "b")
        self.assertEqual(table.probes, 3)
        self.assertEqual(table.max_probe, 2)
        self.assertEqual(table.get(keys[1]), "b")
        self.assertEqual(table.probes, 5)
        self.assertEqual(table.max_probe, 2)
        absent = keys_in_bucket(0, 4, 3)[2]
        self.assertFalse(table.has(absent))
        # Probing walks past both occupied slots to the first empty slot.
        self.assertEqual(table.probes, 8)
        self.assertEqual(table.max_probe, 3)

    def test_tombstone_keeps_search_path_intact(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(2, 4, 3)
        for index, key in enumerate(keys):
            table.put(key, str(index))
        table.delete(keys[1])
        self.assertEqual(table.size, 2)
        self.assertEqual(table.tombstones, 1)
        self.assertEqual(table.get(keys[2]), "2")
        self.assertEqual(table.dump_lines(), [
            f"0: {keys[2]}=2",
            f"2: {keys[0]}=0",
            "3: <tombstone>",
        ])

    def test_insertion_reuses_first_tombstone(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(0, 4, 2)
        table.put(keys[0], "a")
        table.put(keys[1], "b")
        table.delete(keys[0])
        self.assertEqual(table.tombstones, 1)
        self.assertEqual(table.dump_lines(), ["0: <tombstone>", f"1: {keys[1]}=b"])
        table.put(keys[0], "again")
        self.assertEqual(table.tombstones, 0)
        self.assertEqual(table.size, 2)
        self.assertEqual(table.dump_lines(), [f"0: {keys[0]}=again", f"1: {keys[1]}=b"])

    def test_no_collision_when_home_is_a_tombstone(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(0, 4, 2)
        table.put(keys[0], "a")
        table.delete(keys[0])
        table.put(keys[0], "b")
        self.assertEqual(table.collisions, 0)

    def test_tombstones_count_toward_the_resize_threshold(self) -> None:
        table = self.make(4)
        keys = keys_in_bucket(0, 4, 3)
        table.put(keys[0], "a")
        table.put(keys[1], "b")
        table.put(keys[2], "c")
        table.delete(keys[0])
        self.assertEqual(table.size, 2)
        self.assertEqual(table.tombstones, 1)
        # used = 3, so a fourth used slot would cross three quarters of 4.
        table.put(keys[0], "again")
        self.assertEqual(table.capacity, 8)
        self.assertEqual(table.resizes, 1)
        self.assertEqual(table.tombstones, 0)
        self.assertEqual(table.size, 3)

    def test_clear_removes_tombstones(self) -> None:
        table = self.make(8)
        table.put("a", "1")
        table.delete("a")
        self.assertEqual(table.tombstones, 1)
        table.clear()
        self.assertEqual(table.tombstones, 0)
        self.assertEqual(table.dump_lines(), [])
        self.assertEqual(table.size, 0)

    def test_rehash_keeps_all_entries(self) -> None:
        table = self.make(4)
        for index in range(50):
            table.put(f"key{index}", str(index))
        self.assertEqual(table.size, 50)
        self.assertEqual(table.capacity, 128)
        for index in range(50):
            self.assertEqual(table.get(f"key{index}"), str(index))
        self.assertEqual(table.tombstones, 0)

    def test_resize_search_counts_both_lookups_in_probes(self) -> None:
        table = self.make(4)
        for index in range(3):
            table.put(f"p{index}", str(index))
        before = table.probes
        table.put("p3", "3")
        self.assertEqual(table.resizes, 1)
        # One search before the grow plus one after it, each at least 1 probe.
        self.assertGreaterEqual(table.probes - before, 2)


class FactoryTests(unittest.TestCase):
    def test_make_chaining(self) -> None:
        table = make_table("chaining")
        self.assertIsInstance(table, ChainingTable)
        self.assertEqual(table.capacity, 8)

    def test_make_probing_with_capacity(self) -> None:
        table = make_table("probing", 32)
        self.assertIsInstance(table, ProbingTable)
        self.assertEqual(table.capacity, 32)

    def test_make_unknown_raises(self) -> None:
        with self.assertRaises(ValueError):
            make_table("tree")

    def test_power_of_two_validation(self) -> None:
        self.assertTrue(is_power_of_two(4))
        self.assertTrue(is_power_of_two(8))
        self.assertTrue(is_power_of_two(1_048_576))
        self.assertFalse(is_power_of_two(0))
        self.assertFalse(is_power_of_two(2))
        self.assertFalse(is_power_of_two(3))
        self.assertFalse(is_power_of_two(6))
        self.assertFalse(is_power_of_two(2_097_152))


if __name__ == "__main__":
    unittest.main()
