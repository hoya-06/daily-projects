"""Tests for running parsed operations against both tree variants."""

from __future__ import annotations

import unittest

from bstops.engine import execute, format_keys
from bstops.errors import ScriptError
from bstops.script import Source, parse_script


def run_script(lines, variant="plain"):
    return execute(parse_script(Source("test.bst", lines)), variant)


class OutputTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run_script([])
        self.assertEqual(result.output, "")
        self.assertEqual(result.nodes, 0)
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.keys, [])

    def test_basic_output_sequence(self) -> None:
        result = run_script(
            [
                "insert 50 fifty",
                "insert 30 thirty",
                "insert 70 seventy",
                "size",
                "height",
                "empty",
                "contains 30",
                "contains 40",
                "search 70",
                "min",
                "max",
                "predecessor 50",
                "successor 50",
                "traversal inorder",
                "traversal preorder",
                "traversal postorder",
                "traversal level",
                "between 30 70",
            ]
        )
        self.assertEqual(
            result.output,
            "3\n2\nfalse\ntrue\nfalse\nseventy\n30\n70\n30\n70\n"
            "[30, 50, 70]\n[50, 30, 70]\n[30, 70, 50]\n[50, 30, 70]\n"
            "[30, 50, 70]\n",
        )

    def test_empty_tree_and_clear(self) -> None:
        result = run_script(["empty", "size", "height", "traversal inorder", "clear", "empty"])
        self.assertEqual(result.output, "true\n0\n0\n[]\ntrue\n")

    def test_insert_overwrites_value(self) -> None:
        result = run_script(["insert a 1", "insert b 2", "insert a 9", "search a", "size"])
        self.assertEqual(result.output, "9\n2\n")
        self.assertEqual(result.inserts, 3)
        self.assertEqual(result.overwrites, 1)
        self.assertEqual(result.lookups, 1)

    def test_delete_cases_tracked(self) -> None:
        result = run_script(
            [
                "insert 50 fifty",
                "insert 30 thirty",
                "insert 70 seventy",
                "insert 20 twenty",
                "insert 40 forty",
                "insert 60 sixty",
                "delete 20",  # leaf
                "delete 60",  # leaf
                "delete 30",  # one child (40)
                "insert 35 thirtyfive",
                "delete 50",  # two children (40, 70)
                "size",
                "traversal inorder",
            ]
        )
        self.assertEqual(result.deletes, 4)
        self.assertEqual(result.deletes_leaf, 2)
        self.assertEqual(result.deletes_one_child, 1)
        self.assertEqual(result.deletes_two_children, 1)
        self.assertEqual(result.nodes, 3)
        self.assertEqual(result.output, "3\n[35, 40, 70]\n")

    def test_clear_keeps_peak_and_counters(self) -> None:
        result = run_script(
            ["insert a 1", "insert b 2", "clear", "size", "height", "insert c 3", "size"]
        )
        self.assertEqual(result.output, "0\n0\n1\n")
        self.assertEqual(result.nodes, 1)
        self.assertEqual(result.peak_nodes, 2)
        self.assertEqual(result.keys, ["c"])

    def test_dump_lines(self) -> None:
        result = run_script(["insert b 2", "insert a 1", "insert c 3", "dump", "clear", "dump"])
        self.assertEqual(
            result.output,
            "b=2 (h=2, bf=0)\n  a=1 (h=1, bf=0)\n  c=3 (h=1, bf=0)\n",
        )

    def test_unicode_key_order(self) -> None:
        result = run_script(
            ["insert 👋 w", "insert 안녕 h", "insert a x", "insert \ue000 p", "traversal inorder",
             "between 안녕 👋"]
        )
        self.assertEqual(result.output, "[a, 안녕, \ue000, 👋]\n[안녕, \ue000, 👋]\n")

    def test_between_inverted_bounds_gives_empty_list(self) -> None:
        result = run_script(["insert b 2", "insert a 1", "between z a"])
        self.assertEqual(result.output, "[]\n")

    def test_peaks_and_operations(self) -> None:
        result = run_script(["insert a 1", "insert b 2", "insert c 3", "delete b", "contains c"])
        self.assertEqual(result.operations, 5)
        self.assertEqual(result.peak_nodes, 3)
        self.assertEqual(result.lookups, 1)

    def test_plain_has_no_rotation_numbers(self) -> None:
        result = run_script(["insert c 3", "insert b 2", "insert a 1"], "plain")
        self.assertEqual(result.variant, "plain")
        self.assertIsNone(result.rotations)
        self.assertIsNone(result.ll)
        self.assertIsNone(result.rr)
        self.assertIsNone(result.lr)
        self.assertIsNone(result.rl)

    def test_avl_reports_rotations(self) -> None:
        result = run_script(["insert c 3", "insert b 2", "insert a 1"], "avl")
        self.assertEqual(result.variant, "avl")
        self.assertEqual((result.ll, result.rr, result.lr, result.rl), (1, 0, 0, 0))
        self.assertEqual(result.rotations, 1)
        # In-order keys are the same; pre-order shows the rotated root.
        result2 = run_script(["insert c 3", "insert b 2", "insert a 1", "traversal preorder"], "avl")
        self.assertEqual(result2.output, "[b, a, c]\n")

    def test_avl_rotations_all_kinds(self) -> None:
        result = run_script(
            [
                "insert 30 c",
                "insert 20 b",
                "insert 10 a",
                "insert 40 d",
                "insert 50 e",
                "insert 25 f",
                "insert 22 g",
            ],
            "avl",
        )
        self.assertGreaterEqual(result.ll, 1)
        self.assertGreaterEqual(result.rr, 1)
        self.assertEqual(result.rotations, result.ll + result.rr + 2 * (result.lr + result.rl))

    def test_comparisons_exact_for_small_script(self) -> None:
        # insert b: 0 comparisons; insert a: 1; insert c: 1;
        # contains a: 2 (b, a); contains z: 2 (b, c). Total 6.
        result = run_script(["insert b 2", "insert a 1", "insert c 3", "contains a", "contains z"])
        self.assertEqual(result.comparisons, 6)

    def test_keys_code_point_sorted_for_report(self) -> None:
        result = run_script(["insert b 1", "insert a 2", "insert 👋 3"])
        self.assertEqual(result.keys, ["a", "b", "👋"])
        self.assertEqual(format_keys(result.keys), "[a, b, 👋]")


class RuntimeErrorTests(unittest.TestCase):
    def assert_script_error(self, lines, variant, line, column, message):
        with self.assertRaises(ScriptError) as caught:
            run_script(lines, variant)
        error = caught.exception
        self.assertEqual((error.line, error.column), (line, column))
        self.assertEqual(error.message, message)

    def test_search_missing(self) -> None:
        for variant in ("plain", "avl"):
            self.assert_script_error(
                ["insert a 1", "  search ghost"], variant, 2, 3, "key 'ghost' not found."
            )

    def test_delete_missing(self) -> None:
        for variant in ("plain", "avl"):
            self.assert_script_error(
                ["delete ghost"], variant, 1, 1, "key 'ghost' not found."
            )

    def test_min_max_empty(self) -> None:
        for command in ("min", "max"):
            self.assert_script_error([command], "plain", 1, 1, "tree is empty.")
            self.assert_script_error([command], "avl", 1, 1, "tree is empty.")

    def test_min_max_empty_after_clear(self) -> None:
        self.assert_script_error(
            ["insert a 1", "clear", "max"], "avl", 3, 1, "tree is empty."
        )

    def test_predecessor_of_minimum(self) -> None:
        self.assert_script_error(
            ["insert b 1", "insert a 2", "predecessor a"],
            "plain",
            3,
            1,
            "key 'a' has no predecessor.",
        )

    def test_successor_of_maximum(self) -> None:
        self.assert_script_error(
            ["insert b 1", "insert c 2", "successor c"],
            "avl",
            3,
            1,
            "key 'c' has no successor.",
        )

    def test_predecessor_on_empty_tree(self) -> None:
        self.assert_script_error(
            ["predecessor x"], "plain", 1, 1, "key 'x' has no predecessor."
        )

    def test_korean_key_in_error(self) -> None:
        self.assert_script_error(
            ["insert 안녕 세상", "\t search 없는키"],
            "avl",
            2,
            3,
            "key '없는키' not found.",
        )

    def test_failed_run_produces_no_result(self) -> None:
        # The engine raises rather than returning partial output.
        with self.assertRaises(ScriptError):
            run_script(["insert a 1", "size", "search z", "size"])
        # Parsing the whole script first means a later syntax error wins.
        source = Source("s.bst", ["search z", "bogus"])
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(source), "plain")
        self.assertEqual(caught.exception.line, 2)
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")

    def test_traversal_order_validated_at_parse_time(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            parse_script(Source("s.bst", ["traversal sideways"]))
        self.assertEqual(caught.exception.column, 11)


if __name__ == "__main__":
    unittest.main()
