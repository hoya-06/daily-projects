"""Tests for running parsed operations against the min and max heaps."""

from __future__ import annotations

import unittest

from heapops.engine import execute, format_entries, format_entry
from heapops.errors import ScriptError
from heapops.heap import Entry
from heapops.script import Source, parse_script


def run_script(lines, variant="min"):
    return execute(parse_script(Source("test.heap", lines)), variant)


class OutputTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run_script([])
        self.assertEqual(result.output, "")
        self.assertEqual(result.size, 0)
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.entries, [])
        self.assertEqual(result.capacity, 0)
        self.assertEqual(result.peak_size, 0)

    def test_basic_min_sequence(self) -> None:
        result = run_script(
            [
                "push 30 c",
                "push 10 a",
                "push 50 e",
                "push 20 b",
                "size",
                "empty",
                "peek",
                "contains 20",
                "contains 99",
                "pop",
                "pop",
                "size",
            ]
        )
        self.assertEqual(
            result.output,
            "4\nfalse\n10=a\ntrue\nfalse\n10=a\n20=b\n2\n",
        )
        self.assertEqual(result.size, 2)
        self.assertEqual(result.pushes, 4)
        self.assertEqual(result.pops, 2)
        self.assertEqual(result.entries, [("30", "c"), ("50", "e")])
        self.assertEqual(result.peak_size, 4)
        self.assertEqual(result.capacity, 8)
        self.assertEqual(result.reallocations, 1)

    def test_basic_max_sequence(self) -> None:
        result = run_script(
            ["push 30 c", "push 10 a", "push 50 e", "peek", "pop", "pop", "size"],
            "max",
        )
        self.assertEqual(result.output, "50=e\n50=e\n30=c\n1\n")
        self.assertEqual(result.variant, "max")

    def test_empty_and_clear(self) -> None:
        result = run_script(["empty", "size", "clear", "empty", "dump"])
        self.assertEqual(result.output, "true\n0\ntrue\n")

    def test_pop_empty_is_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run_script(["push a 1", "size", "pop", "pop"])
        exc = caught.exception
        self.assertEqual((exc.line, exc.column, exc.message), (4, 1, "heap is empty."))

    def test_peek_empty_is_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run_script(["", "  peek"])
        exc = caught.exception
        self.assertEqual((exc.line, exc.column, exc.message), (2, 3, "heap is empty."))

    def test_delete_missing_is_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run_script(["push a 1", "delete zz"])
        exc = caught.exception
        self.assertEqual((exc.line, exc.column, exc.message), (2, 1, "key 'zz' not found."))

    def test_delete_then_pop_order(self) -> None:
        result = run_script(
            [
                "push 5 e",
                "push 1 a",
                "push 4 d",
                "push 2 b",
                "push 3 c",
                "delete 3",
                "delete 1",
                "sort",
                "size",
            ]
        )
        self.assertEqual(result.output, "2=b\n4=d\n5=e\n3\n")
        self.assertEqual(result.deletes, 2)

    def test_clear_keeps_peak_capacity_counters(self) -> None:
        result = run_script(
            ["push a 1", "push b 2", "clear", "size", "empty", "push c 3", "size"]
        )
        self.assertEqual(result.output, "0\ntrue\n1\n")
        self.assertEqual(result.size, 1)
        self.assertEqual(result.peak_size, 2)
        self.assertEqual(result.capacity, 8)
        self.assertEqual(result.reallocations, 1)
        self.assertEqual(result.entries, [("c", "3")])

    def test_build_sets_contents_and_counts(self) -> None:
        result = run_script(
            [
                "push old x",
                "build 9=i 4=d 7=g 1=a 8=h 5=e 3=c",
                "size",
                "peek",
                "sort",
                "pop",
                "pop",
                "size",
            ]
        )
        self.assertEqual(
            result.output,
            "7\n1=a\n1=a\n3=c\n4=d\n5=e\n7=g\n8=h\n9=i\n1=a\n3=c\n5\n",
        )
        self.assertEqual(result.builds, 1)
        self.assertEqual(result.pushes, 1)
        self.assertEqual(result.pops, 2)
        self.assertEqual(result.peak_size, 7)

    def test_build_is_a_heap_operation_that_replaces(self) -> None:
        result = run_script(["build b=2 a=1 c=3", "size", "build x=9", "size", "peek"])
        self.assertEqual(result.output, "3\n1\nx=9\n")
        self.assertEqual(result.builds, 2)

    def test_dump_output_via_engine(self) -> None:
        result = run_script(
            ["push b 2", "push a 1", "push c 3", "dump", "clear", "dump"]
        )
        self.assertEqual(
            result.output,
            "0: a=1\n  1: b=2\n  2: c=3\n",
        )

    def test_dump_tree_shape(self) -> None:
        result = run_script(
            [
                "build 30=c 10=a 50=e 20=b 40=d",
                "dump",
            ]
        )
        self.assertEqual(
            result.output,
            "0: 10=a\n  1: 20=b\n    3: 30=c\n    4: 40=d\n  2: 50=e\n",
        )

    def test_unicode_key_order_via_engine(self) -> None:
        result = run_script(
            [
                "push 👋 w",
                "push 안녕 h",
                "push a x",
                "push \ue000 p",
                "sort",
            ]
        )
        self.assertEqual(result.output, "a=x\n안녕=h\n\ue000=p\n👋=w\n")

    def test_fifo_ties_via_engine(self) -> None:
        result = run_script(
            ["push k first", "push k second", "push k third", "sort", "pop", "pop", "pop"]
        )
        self.assertEqual(
            result.output, "k=first\nk=second\nk=third\nk=first\nk=second\nk=third\n"
        )

    def test_sort_non_destructive_via_engine(self) -> None:
        result = run_script(["push b 2", "push a 1", "sort", "size", "pop", "pop"])
        self.assertEqual(result.output, "a=1\nb=2\n2\na=1\nb=2\n")
        self.assertEqual(result.sorts, 1)

    def test_sort_on_empty_prints_nothing(self) -> None:
        result = run_script(["sort", "size"])
        self.assertEqual(result.output, "0\n")
        self.assertEqual(result.sorts, 1)

    def test_operations_counts_all_commands(self) -> None:
        result = run_script(
            ["push a 1", "peek", "contains a", "size", "empty", "sort", "dump", "delete a", "size"]
        )
        self.assertEqual(result.operations, 9)
        self.assertEqual(result.output, "a=1\ntrue\n1\nfalse\na=1\n0: a=1\n0\n")

    def test_position_of_runtime_error_after_korean_line(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run_script(["\tdelete 없는키"])
        exc = caught.exception
        self.assertEqual((exc.line, exc.column), (1, 2))
        self.assertEqual(exc.message, "key '없는키' not found.")

    def test_format_helpers(self) -> None:
        self.assertEqual(format_entries([]), "[]")
        self.assertEqual(format_entries([("a", "1"), ("b", "2")]), "[a=1, b=2]")
        self.assertEqual(format_entries([("k", ""), ("k", "a=b")]), "[k=, k=a=b]")
        self.assertEqual(format_entry(Entry("k", "v", 1)), "k=v")

    def test_peak_size_tracks_largest_intermediate(self) -> None:
        result = run_script(
            ["push a 1", "push b 2", "push c 3", "pop", "pop", "push d 4", "size"]
        )
        self.assertEqual(result.peak_size, 3)
        self.assertEqual(result.size, 2)


if __name__ == "__main__":
    unittest.main()
