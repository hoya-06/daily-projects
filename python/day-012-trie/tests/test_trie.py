"""Tests for the character trie: structure, operations and counters."""

from __future__ import annotations

import random
import unittest

from trieops.errors import TrieError
from trieops.trie import Trie, display_char, format_code_point


class TrieBasicsTests(unittest.TestCase):
    def test_empty_trie_state(self) -> None:
        trie = Trie()
        self.assertEqual(trie.size, 0)
        self.assertEqual(trie.nodes, 1)
        self.assertEqual(trie.height(), 0)
        self.assertEqual(trie.all_words(), [])
        self.assertEqual(trie.dump_lines(), [])

    def test_insert_single_word(self) -> None:
        trie = Trie()
        trie.insert("cat")
        self.assertEqual(trie.size, 1)
        self.assertEqual(trie.nodes, 4)
        self.assertEqual(trie.height(), 3)
        self.assertEqual(trie.inserts, 1)
        self.assertEqual(trie.duplicates, 0)
        self.assertEqual(trie.chars_visited, 3)
        self.assertTrue(trie.contains("cat"))
        self.assertEqual(trie.chars_visited, 6)

    def test_insert_duplicate_changes_nothing(self) -> None:
        trie = Trie()
        trie.insert("cat")
        trie.insert("cat")
        self.assertEqual(trie.size, 1)
        self.assertEqual(trie.nodes, 4)
        self.assertEqual(trie.inserts, 2)
        self.assertEqual(trie.duplicates, 1)
        self.assertEqual(trie.chars_visited, 6)

    def test_shared_prefix_shares_nodes(self) -> None:
        trie = Trie()
        for word in ("car", "card", "care", "cat"):
            trie.insert(word)
        self.assertEqual(trie.size, 4)
        # c-a-t + c-a-r-d + e: c, a, r, d, e, t = 6 nodes below the root.
        self.assertEqual(trie.nodes, 7)
        self.assertEqual(trie.height(), 4)
        self.assertEqual(trie.count("ca"), 4)
        self.assertEqual(trie.count("car"), 3)
        self.assertEqual(trie.count("cat"), 1)

    def test_word_that_is_prefix_of_another(self) -> None:
        trie = Trie()
        trie.insert("app")
        trie.insert("apple")
        self.assertEqual(trie.size, 2)
        self.assertEqual(trie.keys("app"), ["app", "apple"])
        self.assertTrue(trie.contains("app"))
        self.assertTrue(trie.contains("apple"))
        self.assertFalse(trie.contains("ap"))

    def test_starts_with_checks_subtree(self) -> None:
        trie = Trie()
        trie.insert("apple")
        self.assertTrue(trie.starts_with("a"))
        self.assertTrue(trie.starts_with("app"))
        self.assertTrue(trie.starts_with("apple"))
        self.assertFalse(trie.starts_with("apples"))
        self.assertFalse(trie.starts_with("b"))
        self.assertFalse(trie.starts_with("apx"))

    def test_empty_queries(self) -> None:
        trie = Trie()
        self.assertFalse(trie.contains("a"))
        self.assertFalse(trie.starts_with("a"))
        self.assertEqual(trie.count("a"), 0)
        self.assertEqual(trie.keys("a"), [])
        self.assertEqual(trie.chars_visited, 4)

    def test_keys_returns_code_point_order(self) -> None:
        trie = Trie()
        for word in ("banana", "apple", "app", "application", "안녕", "👋", "\ue000"):
            trie.insert(word)
        self.assertEqual(
            trie.keys(""),
            ["app", "apple", "application", "banana", "안녕", "\ue000", "👋"],
        )

    def test_keys_with_prefix_lists_only_matches(self) -> None:
        trie = Trie()
        for word in ("app", "apple", "apply", "apt", "bat"):
            trie.insert(word)
        self.assertEqual(trie.keys("app"), ["app", "apple", "apply"])
        self.assertEqual(trie.keys("ap"), ["app", "apple", "apply", "apt"])
        self.assertEqual(trie.keys("aq"), [])
        self.assertEqual(trie.keys("bat"), ["bat"])
        self.assertEqual(trie.keys("batx"), [])

    def test_unicode_code_point_keys(self) -> None:
        trie = Trie()
        trie.insert("가")
        trie.insert("가나")
        trie.insert("😀")
        trie.insert("👋")
        self.assertEqual(trie.keys(""), ["가", "가나", "👋", "😀"])
        self.assertEqual(trie.count("가"), 2)
        self.assertTrue(trie.contains("😀"))
        self.assertEqual(trie.height(), 2)

    def test_nul_inside_words(self) -> None:
        trie = Trie()
        trie.insert("a\x00b")
        trie.insert("a\x00c")
        trie.insert("a")
        self.assertEqual(trie.size, 3)
        self.assertEqual(trie.keys("a\x00"), ["a\x00b", "a\x00c"])
        self.assertTrue(trie.contains("a\x00b"))
        self.assertEqual(trie.count("a"), 3)
        self.assertIn("\\u0000", "\n".join(trie.dump_lines()))


class TrieDeletionTests(unittest.TestCase):
    def test_delete_leaf_prunes_path(self) -> None:
        trie = Trie()
        trie.insert("cat")
        trie.delete("cat")
        self.assertEqual(trie.size, 0)
        self.assertEqual(trie.nodes, 1)
        self.assertEqual(trie.deletes, 1)
        self.assertEqual(trie.pruned_nodes, 3)
        self.assertEqual(trie.height(), 0)

    def test_delete_shared_leaf_prunes_only_tail(self) -> None:
        trie = Trie()
        trie.insert("car")
        trie.insert("card")
        trie.delete("card")
        self.assertEqual(trie.size, 1)
        self.assertEqual(trie.nodes, 4)  # root, c, a, r
        self.assertEqual(trie.pruned_nodes, 1)
        self.assertEqual(trie.keys(""), ["car"])

    def test_delete_word_that_is_prefix_keeps_children(self) -> None:
        trie = Trie()
        trie.insert("app")
        trie.insert("apple")
        trie.delete("app")
        self.assertEqual(trie.size, 1)
        self.assertFalse(trie.contains("app"))
        self.assertTrue(trie.contains("apple"))
        self.assertEqual(trie.pruned_nodes, 0)
        self.assertEqual(trie.keys(""), ["apple"])
        self.assertEqual(trie.height(), 5)

    def test_delete_missing_word_is_error(self) -> None:
        trie = Trie()
        trie.insert("cat")
        with self.assertRaises(TrieError) as caught:
            trie.delete("car")
        self.assertEqual(str(caught.exception), "word 'car' not found.")
        self.assertEqual(trie.size, 1)
        self.assertEqual(trie.deletes, 0)

    def test_delete_missing_at_prefix_is_error(self) -> None:
        trie = Trie()
        trie.insert("cat")
        with self.assertRaises(TrieError) as caught:
            trie.delete("c")
        self.assertEqual(str(caught.exception), "word 'c' not found.")
        self.assertEqual(trie.nodes, 4)

    def test_delete_empty_trie_is_error(self) -> None:
        trie = Trie()
        with self.assertRaises(TrieError) as caught:
            trie.delete("a")
        self.assertEqual(str(caught.exception), "word 'a' not found.")

    def test_delete_then_reinsert(self) -> None:
        trie = Trie()
        trie.insert("dog")
        trie.delete("dog")
        trie.insert("dog")
        self.assertEqual(trie.size, 1)
        self.assertEqual(trie.nodes, 4)
        self.assertEqual(trie.pruned_nodes, 3)
        self.assertEqual(trie.keys(""), ["dog"])

    def test_delete_every_word_returns_to_root(self) -> None:
        words = ["a", "ab", "abc", "abd", "b", "ba", "안녕", "👋"]
        trie = Trie()
        for word in words:
            trie.insert(word)
        created = trie.nodes - 1
        for word in words:
            trie.delete(word)
        self.assertEqual(trie.size, 0)
        self.assertEqual(trie.nodes, 1)
        self.assertEqual(trie.height(), 0)
        self.assertEqual(trie.pruned_nodes, created)

    def test_pruned_nodes_total_matches_created_nodes(self) -> None:
        words = ["car", "card", "care", "cat", "dog", "do"]
        trie = Trie()
        for word in words:
            trie.insert(word)
        created = trie.nodes - 1
        for word in words:
            trie.delete(word)
        self.assertEqual(trie.pruned_nodes, created)
        self.assertEqual(trie.nodes, 1)

    def test_delete_nul_word(self) -> None:
        trie = Trie()
        trie.insert("a\x00b")
        trie.delete("a\x00b")
        self.assertEqual(trie.size, 0)
        self.assertEqual(trie.nodes, 1)
        with self.assertRaises(TrieError) as caught:
            trie.delete("a\x00b")
        self.assertEqual(str(caught.exception), "word 'a\x00b' not found.")


class TrieClearBuildTests(unittest.TestCase):
    def test_clear_keeps_counters(self) -> None:
        trie = Trie()
        trie.insert("apple")
        trie.contains("apple")
        trie.clear()
        self.assertEqual(trie.size, 0)
        self.assertEqual(trie.nodes, 1)
        self.assertEqual(trie.height(), 0)
        self.assertEqual(trie.inserts, 1)
        self.assertEqual(trie.lookups, 1)
        self.assertEqual(trie.chars_visited, 10)

    def test_build_replaces_contents(self) -> None:
        trie = Trie()
        trie.insert("old")
        trie.build(["cat", "car", "cards"])
        self.assertEqual(trie.size, 3)
        self.assertEqual(trie.builds, 1)
        self.assertFalse(trie.contains("old"))
        self.assertEqual(trie.keys(""), ["car", "cards", "cat"])

    def test_build_counts_inserts_and_duplicates(self) -> None:
        trie = Trie()
        trie.build(["a", "ab", "a"])
        self.assertEqual(trie.size, 2)
        self.assertEqual(trie.inserts, 3)
        self.assertEqual(trie.duplicates, 1)
        self.assertEqual(trie.builds, 1)
        self.assertEqual(trie.chars_visited, 4)

    def test_build_does_not_count_pruned(self) -> None:
        trie = Trie()
        trie.insert("old")
        trie.build(["new"])
        self.assertEqual(trie.pruned_nodes, 0)
        self.assertEqual(trie.nodes, 4)

    def test_build_empty_list_is_noop_after_clear(self) -> None:
        trie = Trie()
        trie.insert("old")
        trie.build([])
        self.assertEqual(trie.size, 0)
        self.assertEqual(trie.nodes, 1)
        self.assertEqual(trie.builds, 1)
        self.assertFalse(trie.contains("old"))


class TrieLongestPrefixTests(unittest.TestCase):
    def test_longest_prefix_exact_word(self) -> None:
        trie = Trie()
        trie.insert("app")
        self.assertEqual(trie.longest_prefix("app"), "app")

    def test_longest_prefix_of_longer_text(self) -> None:
        trie = Trie()
        for word in ("app", "apple", "application"):
            trie.insert(word)
        self.assertEqual(trie.longest_prefix("applesauce"), "apple")
        self.assertEqual(trie.longest_prefix("applications"), "application")
        self.assertEqual(trie.longest_prefix("applet"), "apple")
        self.assertEqual(trie.longest_prefix("app"), "app")
        self.assertEqual(trie.longest_prefix("apply"), "app")

    def test_longest_prefix_absent_is_error(self) -> None:
        trie = Trie()
        trie.insert("cat")
        with self.assertRaises(TrieError) as caught:
            trie.longest_prefix("cab")
        self.assertEqual(str(caught.exception), "no stored word is a prefix of 'cab'.")
        self.assertEqual(trie.lookups, 1)

    def test_longest_prefix_empty_trie_is_error(self) -> None:
        trie = Trie()
        with self.assertRaises(TrieError) as caught:
            trie.longest_prefix("anything")
        self.assertEqual(
            str(caught.exception), "no stored word is a prefix of 'anything'."
        )

    def test_longest_prefix_counts_examined_characters(self) -> None:
        trie = Trie()
        trie.insert("ab")
        self.assertEqual(trie.longest_prefix("abc"), "ab")
        self.assertEqual(trie.chars_visited, 5)
        # Walk stops at the missing third character, which is still examined.
        self.assertEqual(trie.longest_prefix("abx"), "ab")
        self.assertEqual(trie.chars_visited, 8)

    def test_longest_prefix_unicode_and_nul(self) -> None:
        trie = Trie()
        trie.insert("안녕")
        trie.insert("안녕하세요")
        trie.insert("a\x00b")
        self.assertEqual(trie.longest_prefix("안녕하세요!"), "안녕하세요")
        self.assertEqual(trie.longest_prefix("안녕히"), "안녕")
        self.assertEqual(trie.longest_prefix("a\x00bc"), "a\x00b")
        with self.assertRaises(TrieError):
            trie.longest_prefix("안")


class TrieDumpTests(unittest.TestCase):
    def test_dump_preorder_with_markers(self) -> None:
        trie = Trie()
        trie.insert("app")
        trie.insert("apple")
        trie.insert("bat")
        self.assertEqual(
            trie.dump_lines(),
            [
                "U+0061 a (words=2)",
                "  U+0070 p (words=2)",
                "    U+0070 p (words=2, terminal)",
                "      U+006C l (words=1)",
                "        U+0065 e (words=1, terminal)",
                "U+0062 b (words=1)",
                "  U+0061 a (words=1)",
                "    U+0074 t (words=1, terminal)",
            ],
        )

    def test_dump_shows_control_characters_escaped(self) -> None:
        trie = Trie()
        trie.insert("a\x00b")
        trie.insert("a\x7fb")
        lines = trie.dump_lines()
        self.assertEqual(lines[1], "  U+0000 \\u0000 (words=1)")
        self.assertEqual(lines[2], "    U+0062 b (words=1, terminal)")
        self.assertEqual(lines[3], "  U+007F \\u007F (words=1)")

    def test_dump_prints_supplementary_code_points_as_five_hex_digits(self) -> None:
        trie = Trie()
        trie.insert("👋")
        self.assertEqual(trie.dump_lines(), ["U+1F44B 👋 (words=1, terminal)"])

    def test_dump_korean(self) -> None:
        trie = Trie()
        trie.insert("안녕")
        self.assertEqual(
            trie.dump_lines(),
            [
                "U+C548 안 (words=1)",
                "  U+B155 녕 (words=1, terminal)",
            ],
        )

    def test_dump_children_sorted_by_code_point(self) -> None:
        trie = Trie()
        for ch in ("z", "a", "m", "👋", "\ue000"):
            trie.insert(ch)
        lines = trie.dump_lines()
        self.assertEqual(
            [line.split()[0] for line in lines],
            ["U+0061", "U+006D", "U+007A", "U+E000", "U+1F44B"],
        )

    def test_format_helpers(self) -> None:
        self.assertEqual(format_code_point(0x61), "U+0061")
        self.assertEqual(format_code_point(0x1F44B), "U+1F44B")
        self.assertEqual(display_char(0x61), "a")
        self.assertEqual(display_char(0x00), "\\u0000")
        self.assertEqual(display_char(0x1F), "\\u001F")
        self.assertEqual(display_char(0x7F), "\\u007F")
        self.assertEqual(display_char(0x20), " ")


class TrieCounterTests(unittest.TestCase):
    def test_lookups_count_each_query(self) -> None:
        trie = Trie()
        trie.insert("app")
        trie.contains("app")
        trie.starts_with("a")
        trie.count("ap")
        trie.keys("a")
        trie.longest_prefix("apple")
        self.assertEqual(trie.lookups, 5)

    def test_chars_visited_on_failed_walk_counts_failing_char(self) -> None:
        trie = Trie()
        trie.insert("abc")
        self.assertEqual(trie.chars_visited, 3)
        self.assertFalse(trie.contains("abx"))
        self.assertEqual(trie.chars_visited, 6)
        self.assertEqual(trie.count("xyz"), 0)
        self.assertEqual(trie.chars_visited, 7)

    def test_height_after_operations(self) -> None:
        trie = Trie()
        trie.insert("a")
        self.assertEqual(trie.height(), 1)
        trie.insert("abcdef")
        self.assertEqual(trie.height(), 6)
        trie.delete("abcdef")
        self.assertEqual(trie.height(), 1)
        trie.delete("a")
        self.assertEqual(trie.height(), 0)


class TrieRandomizedTests(unittest.TestCase):
    def test_random_operations_match_reference_model(self) -> None:
        rng = random.Random(12345)
        alphabet = "abc안👋\ue000"
        model: set[str] = set()
        trie = Trie()
        words_pool = []
        for _ in range(120):
            length = rng.randint(1, 5)
            words_pool.append("".join(rng.choice(alphabet) for _ in range(length)))

        for _ in range(400):
            word = rng.choice(words_pool)
            choice = rng.randint(0, 5)
            if choice == 0:
                trie.insert(word)
                model.add(word)
            elif choice == 1 and word in model:
                trie.delete(word)
                model.remove(word)
            elif choice == 2:
                self.assertEqual(trie.contains(word), word in model)
            elif choice == 3:
                self.assertEqual(trie.starts_with(word), any(w.startswith(word) for w in model))
            elif choice == 4:
                self.assertEqual(trie.count(word), sum(1 for w in model if w.startswith(word)))
            else:
                self.assertEqual(trie.keys(word), sorted(w for w in model if w.startswith(word)))

            self.assertEqual(trie.size, len(model))
            self.assertEqual(trie.keys(""), sorted(model))
            self.assertEqual(trie.nodes, 1 + _model_nodes(model))

    def test_stress_200_words_then_delete_all(self) -> None:
        trie = Trie()
        words = [f"word{index:03d}" for index in range(200)]
        for word in words:
            trie.insert(word)
        self.assertEqual(trie.size, 200)
        self.assertEqual(trie.height(), 7)
        self.assertEqual(trie.keys("word1")[0], "word100")
        self.assertEqual(len(trie.keys("word")), 200)
        created = trie.nodes - 1
        for word in words:
            trie.delete(word)
        self.assertEqual(trie.nodes, 1)
        self.assertEqual(trie.pruned_nodes, created)
        self.assertEqual(trie.size, 0)

    def test_long_word(self) -> None:
        trie = Trie()
        word = "a" * 2000
        trie.insert(word)
        self.assertEqual(trie.height(), 2000)
        self.assertTrue(trie.contains(word))
        self.assertEqual(trie.count("a" * 1999), 1)
        trie.delete(word)
        self.assertEqual(trie.nodes, 1)


def _model_nodes(words: set[str]) -> int:
    """Counts trie nodes for *words* (excluding the root) independently."""
    prefixes: set[str] = set()
    for word in words:
        for index in range(1, len(word) + 1):
            prefixes.add(word[:index])
    return len(prefixes)


if __name__ == "__main__":
    unittest.main()
