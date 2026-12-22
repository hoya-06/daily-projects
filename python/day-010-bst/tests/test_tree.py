"""Tests for the plain and AVL binary search trees built from scratch."""

from __future__ import annotations

import random
import unittest

from bstops.errors import TreeError
from bstops.tree import (
    AvlTree,
    PlainTree,
    compare_keys,
    make_tree,
)


def build(tree, pairs):
    for key, value in pairs:
        tree.insert(key, value)
    return tree


def assert_avl_invariants(test: unittest.TestCase, tree) -> None:
    """Checks BST order, stored heights and balance factors -1..1 everywhere."""
    if tree.root is None:
        test.assertEqual(tree.size, 0)
        return
    stack = [(tree.root, None, None, False)]
    seen = 0
    heights = {}
    while stack:
        node, low, high, visited = stack.pop()
        if not visited:
            test.assertIsNotNone(node)
            if low is not None:
                test.assertLess(low, node.key)
            if high is not None:
                test.assertLess(node.key, high)
            stack.append((node, low, high, True))
            if node.right is not None:
                stack.append((node.right, node.key, high, False))
            if node.left is not None:
                stack.append((node.left, low, node.key, False))
        else:
            seen += 1
            left_h = 0 if node.left is None else heights[id(node.left)]
            right_h = 0 if node.right is None else heights[id(node.right)]
            test.assertEqual(node.height, 1 + max(left_h, right_h))
            test.assertLessEqual(abs(left_h - right_h), 1)
            heights[id(node)] = node.height
    test.assertEqual(seen, tree.size)


class KeyOrderTests(unittest.TestCase):
    def test_ascii_order(self) -> None:
        self.assertEqual(compare_keys("a", "b"), -1)
        self.assertEqual(compare_keys("b", "a"), 1)
        self.assertEqual(compare_keys("a", "a"), 0)

    def test_prefix_comes_first(self) -> None:
        self.assertEqual(compare_keys("ab", "abc"), -1)
        self.assertEqual(compare_keys("abc", "ab"), 1)

    def test_code_point_order_not_utf16(self) -> None:
        # U+E000 is above U+1F44B in UTF-16 code-unit order (0xE000 > 0xD83D)
        # but below it in code-point order (0xE000 < 0x1F44B).
        self.assertEqual(compare_keys("\ue000", "\U0001f44b"), -1)
        self.assertEqual(compare_keys("\U0001f44b", "\ue000"), 1)

    def test_korean_and_emoji_order(self) -> None:
        self.assertEqual(compare_keys("안녕", "👋"), -1)
        self.assertEqual(compare_keys("A", "가"), -1)
        self.assertEqual(compare_keys("가", "힣"), -1)

    def test_make_tree(self) -> None:
        self.assertIsInstance(make_tree("plain"), PlainTree)
        self.assertIsInstance(make_tree("avl"), AvlTree)
        with self.assertRaises(ValueError):
            make_tree("splay")


class CommonTreeContract:
    """Behaviour both variants share, run for each subclass."""

    def make(self):
        raise NotImplementedError

    def test_new_tree_is_empty(self) -> None:
        tree = self.make()
        self.assertIsNone(tree.root)
        self.assertEqual(tree.size, 0)
        self.assertEqual(tree.height, 0)
        self.assertEqual(tree.leaves(), 0)
        self.assertEqual(tree.keys(), [])
        self.assertEqual(tree.dump_lines(), [])

    def test_insert_returns_false_for_new_key(self) -> None:
        tree = self.make()
        self.assertFalse(tree.insert("b", "1"))
        self.assertEqual(tree.size, 1)

    def test_insert_existing_key_overwrites(self) -> None:
        tree = self.make()
        tree.insert("b", "1")
        self.assertTrue(tree.insert("b", "2"))
        self.assertEqual(tree.size, 1)
        self.assertEqual(tree.search("b"), "2")

    def test_search_returns_value(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3")])
        self.assertEqual(tree.search("a"), "1")
        self.assertEqual(tree.search("c"), "3")

    def test_search_missing_raises(self) -> None:
        tree = build(self.make(), [("b", "2")])
        with self.assertRaises(TreeError) as caught:
            tree.search("z")
        self.assertEqual(str(caught.exception), "key 'z' not found.")

    def test_contains(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1")])
        self.assertTrue(tree.contains("a"))
        self.assertFalse(tree.contains("z"))

    def test_inorder_is_sorted(self) -> None:
        tree = build(self.make(), [("d", "4"), ("b", "2"), ("f", "6"), ("a", "1")])
        self.assertEqual(tree.traverse("inorder"), ["a", "b", "d", "f"])
        self.assertEqual(tree.keys(), ["a", "b", "d", "f"])

    def test_preorder(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3")])
        self.assertEqual(tree.traverse("preorder"), ["b", "a", "c"])

    def test_postorder(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3")])
        self.assertEqual(tree.traverse("postorder"), ["a", "c", "b"])

    def test_level_order(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3"), ("d", "4")])
        self.assertEqual(tree.traverse("level"), ["b", "a", "c", "d"])

    def test_traversals_of_empty_tree(self) -> None:
        tree = self.make()
        for order in ("inorder", "preorder", "postorder", "level"):
            self.assertEqual(tree.traverse(order), [])

    def test_min_and_max(self) -> None:
        tree = build(self.make(), [("m", "0"), ("c", "0"), ("x", "0"), ("a", "0")])
        self.assertEqual(tree.min_key(), "a")
        self.assertEqual(tree.max_key(), "x")

    def test_min_and_max_on_empty(self) -> None:
        tree = self.make()
        for method in (tree.min_key, tree.max_key):
            with self.assertRaises(TreeError) as caught:
                method()
            self.assertEqual(str(caught.exception), "tree is empty.")

    def test_predecessor_and_successor(self) -> None:
        tree = build(self.make(), [("d", "0"), ("b", "0"), ("f", "0"), ("a", "0")])
        self.assertEqual(tree.predecessor("d"), "b")
        self.assertEqual(tree.predecessor("b"), "a")
        self.assertEqual(tree.successor("d"), "f")
        self.assertEqual(tree.successor("b"), "d")

    def test_predecessor_works_for_missing_key(self) -> None:
        tree = build(self.make(), [("d", "0"), ("b", "0"), ("f", "0")])
        self.assertEqual(tree.predecessor("e"), "d")
        self.assertEqual(tree.successor("e"), "f")

    def test_predecessor_of_minimum_raises(self) -> None:
        tree = build(self.make(), [("b", "0"), ("a", "0")])
        with self.assertRaises(TreeError) as caught:
            tree.predecessor("a")
        self.assertEqual(str(caught.exception), "key 'a' has no predecessor.")

    def test_successor_of_maximum_raises(self) -> None:
        tree = build(self.make(), [("b", "0"), ("c", "0")])
        with self.assertRaises(TreeError) as caught:
            tree.successor("c")
        self.assertEqual(str(caught.exception), "key 'c' has no successor.")

    def test_delete_leaf(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3")])
        tree.delete("a")
        self.assertEqual(tree.keys(), ["b", "c"])
        self.assertEqual(tree.deletes_leaf, 1)
        self.assertEqual(tree.size, 2)

    def test_delete_one_child(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3"), ("d", "4")])
        tree.delete("c")
        self.assertEqual(tree.keys(), ["a", "b", "d"])
        self.assertEqual(tree.deletes_one_child, 1)

    def test_delete_two_children_uses_successor(self) -> None:
        tree = build(
            self.make(),
            [("d", "4"), ("b", "2"), ("f", "6"), ("c", "3"), ("e", "5"), ("g", "7")],
        )
        tree.delete("d")
        self.assertEqual(tree.keys(), ["b", "c", "e", "f", "g"])
        self.assertFalse(tree.contains("d"))
        self.assertEqual(tree.search("e"), "5")
        self.assertEqual(tree.deletes_two_children, 1)

    def test_delete_root_with_two_children(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3")])
        tree.delete("b")
        self.assertEqual(tree.keys(), ["a", "c"])
        self.assertEqual(tree.size, 2)

    def test_delete_only_node(self) -> None:
        tree = build(self.make(), [("a", "1")])
        tree.delete("a")
        self.assertEqual(tree.size, 0)
        self.assertEqual(tree.height, 0)
        self.assertEqual(tree.keys(), [])

    def test_delete_missing_raises(self) -> None:
        tree = build(self.make(), [("a", "1")])
        with self.assertRaises(TreeError) as caught:
            tree.delete("z")
        self.assertEqual(str(caught.exception), "key 'z' not found.")
        self.assertEqual(tree.size, 1)

    def test_clear_resets_tree_but_keeps_statistics(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1")])
        comparisons = tree.comparisons
        tree.clear()
        self.assertEqual(tree.size, 0)
        self.assertEqual(tree.height, 0)
        self.assertEqual(tree.keys(), [])
        self.assertEqual(tree.comparisons, comparisons)
        self.assertFalse(tree.insert("z", "9"))
        self.assertEqual(tree.keys(), ["z"])

    def test_between_inclusive(self) -> None:
        tree = build(self.make(), [(str(i), str(i)) for i in [5, 2, 8, 1, 3, 7, 9]])
        self.assertEqual(tree.between("2", "7"), ["2", "3", "5", "7"])
        self.assertEqual(tree.between("5", "5"), ["5"])
        self.assertEqual(tree.between("1", "9"), ["1", "2", "3", "5", "7", "8", "9"])

    def test_between_empty_result_and_inverted_bounds(self) -> None:
        tree = build(self.make(), [("c", "0"), ("a", "0")])
        self.assertEqual(tree.between("d", "z"), [])
        self.assertEqual(tree.between("z", "a"), [])
        self.assertEqual(self.make().between("a", "z"), [])

    def test_heights(self) -> None:
        tree = self.make()
        tree.insert("b", "0")
        self.assertEqual(tree.height, 1)
        tree.insert("a", "0")
        self.assertEqual(tree.height, 2)
        tree.insert("c", "0")
        self.assertEqual(tree.height, 2)

    def test_leaves(self) -> None:
        tree = build(self.make(), [("b", "0"), ("a", "0"), ("c", "0")])
        self.assertEqual(tree.leaves(), 2)
        tree.insert("d", "0")
        self.assertEqual(tree.leaves(), 2)

    def test_dump_shape_and_fields(self) -> None:
        tree = build(self.make(), [("b", "2"), ("a", "1"), ("c", "3")])
        self.assertEqual(
            tree.dump_lines(),
            [
                "b=2 (h=2, bf=0)",
                "  a=1 (h=1, bf=0)",
                "  c=3 (h=1, bf=0)",
            ],
        )

    def test_unicode_keys(self) -> None:
        tree = build(self.make(), [("👋", "bye"), ("안녕", "hi"), ("a", "x")])
        self.assertEqual(tree.keys(), ["a", "안녕", "👋"])
        self.assertEqual(tree.search("👋"), "bye")
        self.assertEqual(tree.between("a", "안녕"), ["a", "안녕"])

    def test_empty_string_key_and_value(self) -> None:
        tree = self.make()
        tree.insert("", "")
        tree.insert("a", "")
        self.assertEqual(tree.keys(), ["", "a"])
        self.assertEqual(tree.search(""), "")
        self.assertEqual(tree.search("a"), "")

    def test_nul_in_key_and_value(self) -> None:
        tree = self.make()
        tree.insert("a\x00b", "x\x00y")
        self.assertEqual(tree.search("a\x00b"), "x\x00y")
        self.assertEqual(tree.keys(), ["a\x00b"])

    def test_statistics_counters(self) -> None:
        tree = build(self.make(), [("b", "0"), ("a", "0"), ("c", "0")])
        # b: 0 comparisons, a: 1 (b), c: 1 (b) = 2.
        self.assertEqual(tree.comparisons, 2)
        tree.contains("a")
        self.assertEqual(tree.comparisons, 4)
        tree.delete("b")
        self.assertEqual(tree.deletes, 1)
        self.assertEqual(tree.comparisons, 5)


class PlainTreeTests(CommonTreeContract, unittest.TestCase):
    def make(self):
        return PlainTree()

    def test_sorted_insert_is_a_chain(self) -> None:
        keys = [f"k{i:02d}" for i in range(1, 11)]
        tree = build(PlainTree(), [(key, "v") for key in keys])
        self.assertEqual(tree.height, 10)
        self.assertEqual(tree.leaves(), 1)
        self.assertEqual(tree.rotations, 0)
        self.assertEqual(tree.traverse("preorder"), keys)

    def test_plain_never_rotates(self) -> None:
        tree = build(PlainTree(), [("c", "0"), ("b", "0"), ("a", "0")])
        self.assertEqual(tree.search("c"), "0")
        self.assertEqual(tree.rotations, 0)
        self.assertEqual(tree.ll + tree.rr + tree.lr + tree.rl, 0)
        self.assertEqual(tree.height, 3)

    def test_plain_bst_order_after_deletes(self) -> None:
        tree = build(PlainTree(), [(str(i), str(i)) for i in [50, 30, 70, 20, 40, 60, 80]])
        for key in ["20", "30", "50", "70", "80"]:
            tree.delete(key)
            self.assertEqual(tree.keys(), sorted(tree.keys()))
        self.assertEqual(tree.keys(), ["40", "60"])


class AvlTreeTests(CommonTreeContract, unittest.TestCase):
    def make(self):
        return AvlTree()

    def test_ll_rotation(self) -> None:
        tree = build(AvlTree(), [("30", "c"), ("20", "b"), ("10", "a")])
        self.assertEqual(tree.ll, 1)
        self.assertEqual(tree.rr, 0)
        self.assertEqual(tree.rotations, 1)
        self.assertEqual(tree.keys(), ["10", "20", "30"])
        self.assertEqual(tree.traverse("preorder"), ["20", "10", "30"])
        self.assertEqual(tree.height, 2)

    def test_rr_rotation(self) -> None:
        tree = build(AvlTree(), [("10", "a"), ("20", "b"), ("30", "c")])
        self.assertEqual(tree.rr, 1)
        self.assertEqual(tree.rotations, 1)
        self.assertEqual(tree.traverse("preorder"), ["20", "10", "30"])

    def test_lr_rotation(self) -> None:
        tree = build(AvlTree(), [("30", "c"), ("10", "a"), ("20", "b")])
        self.assertEqual(tree.lr, 1)
        self.assertEqual(tree.rotations, 2)
        self.assertEqual(tree.traverse("preorder"), ["20", "10", "30"])

    def test_rl_rotation(self) -> None:
        tree = build(AvlTree(), [("10", "a"), ("30", "c"), ("20", "b")])
        self.assertEqual(tree.rl, 1)
        self.assertEqual(tree.rotations, 2)
        self.assertEqual(tree.traverse("preorder"), ["20", "10", "30"])

    def test_rotation_total_formula(self) -> None:
        tree = build(AvlTree(), [("30", "c"), ("10", "a"), ("20", "b")])
        tree.insert("40", "d")
        tree.insert("50", "e")
        self.assertEqual(
            tree.rotations, tree.ll + tree.rr + 2 * (tree.lr + tree.rl)
        )

    def test_sorted_insert_keeps_avl_height_logarithmic(self) -> None:
        keys = [f"k{i:02d}" for i in range(1, 65)]
        tree = build(AvlTree(), [(key, "v") for key in keys])
        self.assertEqual(tree.size, 64)
        self.assertEqual(tree.height, 7)
        self.assertEqual(tree.keys(), keys)
        self.assertEqual(
            tree.rotations, tree.ll + tree.rr + 2 * (tree.lr + tree.rl)
        )
        assert_avl_invariants(self, tree)

    def test_reverse_sorted_insert(self) -> None:
        keys = [f"k{i:02d}" for i in range(64, 0, -1)]
        tree = build(AvlTree(), [(key, "v") for key in keys])
        self.assertEqual(tree.height, 7)
        assert_avl_invariants(self, tree)

    def test_avl_delete_leaf_rotates_when_needed(self) -> None:
        # 30(left 20(left 10), right 40); delete 40 leaves 30 left-heavy by 2
        # with a left-heavy left child -> LL rotation.
        tree = build(AvlTree(), [("30", "c"), ("20", "b"), ("10", "a"), ("40", "d")])
        tree.delete("40")
        self.assertEqual(tree.traverse("preorder"), ["20", "10", "30"])
        self.assertEqual(tree.ll, 1)
        self.assertEqual(tree.height, 2)
        assert_avl_invariants(self, tree)

    def test_avl_delete_one_child_rotates(self) -> None:
        tree = build(
            AvlTree(),
            [("40", "d"), ("20", "b"), ("60", "f"), ("10", "a"), ("30", "c")],
        )
        tree.delete("60")
        self.assertEqual(tree.height, 3)
        assert_avl_invariants(self, tree)
        self.assertEqual(tree.keys(), ["10", "20", "30", "40"])

    def test_avl_delete_two_children_stays_balanced(self) -> None:
        tree = build(
            AvlTree(),
            [(str(i), str(i)) for i in [50, 25, 75, 10, 37, 62, 87, 5, 15, 30, 45]],
        )
        tree.delete("50")
        self.assertEqual(tree.deletes_two_children, 1)
        self.assertEqual(
            tree.keys(), sorted(["5", "10", "15", "25", "30", "37", "45", "62", "75", "87"])
        )
        assert_avl_invariants(self, tree)

    def test_random_operations_keep_avl_invariants(self) -> None:
        generator = random.Random(1010)
        tree = AvlTree()
        present = {}
        for _ in range(400):
            key = str(generator.randint(0, 60))
            action = generator.randint(0, 2)
            if action == 0:
                value = f"v{generator.randint(0, 999)}"
                replaced = tree.insert(key, value)
                self.assertEqual(replaced, key in present)
                present[key] = value
            elif action == 1 and present:
                key = generator.choice(list(present))
                tree.delete(key)
                del present[key]
            else:
                self.assertEqual(tree.contains(key), key in present)
            if tree.size != len(present):
                self.fail("size drifted")
            assert_avl_invariants(self, tree)
            self.assertEqual(tree.keys(), sorted(present))
        self.assertEqual(tree.deletes, tree.deletes_leaf + tree.deletes_one_child + tree.deletes_two_children)

    def test_deep_sorted_tree_is_iterative(self) -> None:
        plain = build(PlainTree(), [(f"k{i:04d}", "v") for i in range(1500)])
        self.assertEqual(plain.height, 1500)
        self.assertEqual(len(plain.keys()), 1500)
        self.assertEqual(plain.leaves(), 1)
        self.assertEqual(len(plain.dump_lines()), 1500)
        plain.delete("k0000")
        self.assertEqual(plain.size, 1499)
        plain.clear()
        self.assertEqual(plain.size, 0)


if __name__ == "__main__":
    unittest.main()
