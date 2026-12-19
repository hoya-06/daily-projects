"""Tests for the LCS table and the edit script it produces."""

from __future__ import annotations

import unittest
from typing import List

from unidiff.errors import InputError
from unidiff.lcs import (
    DELETE,
    EQUAL,
    INSERT,
    MAX_DP_CELLS,
    Op,
    build_script,
    lcs_length,
)
from unidiff.reader import Line, split_lines


def lines(text: str) -> List[Line]:
    return split_lines(text)


def kinds(ops: List[Op]) -> str:
    return "".join(op.kind for op in ops)


def apply(ops: List[Op], old: List[Line]) -> List[Line]:
    """Replays the script against *old* and returns the resulting new lines."""
    result: List[Line] = []
    position = 0
    for op in ops:
        if op.kind == EQUAL:
            if old[position] != op.line:
                raise AssertionError("equal op does not match the old line")
            result.append(op.line)
            position += 1
        elif op.kind == DELETE:
            if old[position] != op.line:
                raise AssertionError("delete op does not match the old line")
            position += 1
        else:
            result.append(op.line)
    if position != len(old):
        raise AssertionError("script did not consume the whole old file")
    return result


class LcsLengthTests(unittest.TestCase):
    def test_empty_old(self) -> None:
        self.assertEqual(lcs_length([], lines("a\n")), 0)

    def test_empty_new(self) -> None:
        self.assertEqual(lcs_length(lines("a\n"), []), 0)

    def test_both_empty(self) -> None:
        self.assertEqual(lcs_length([], []), 0)

    def test_identical(self) -> None:
        self.assertEqual(lcs_length(lines("a\nb\nc\n"), lines("a\nb\nc\n")), 3)

    def test_one_common_line(self) -> None:
        self.assertEqual(lcs_length(lines("a\nb\nc\n"), lines("x\nb\ny\n")), 1)

    def test_disjoint(self) -> None:
        self.assertEqual(lcs_length(lines("a\nb\n"), lines("x\ny\n")), 0)

    def test_repeated_lines(self) -> None:
        # LCS of "a b a b" and "b a b a" is "a b a" or "b a b" (length 3).
        self.assertEqual(lcs_length(lines("a\nb\na\nb\n"), lines("b\na\nb\na\n")), 3)

    def test_newline_flag_counts_as_different(self) -> None:
        old = [Line("a", True), Line("b", False)]
        new = [Line("a", True), Line("b", True)]
        self.assertEqual(lcs_length(old, new), 1)

    def test_table_limit_is_enforced(self) -> None:
        old = [Line(f"o{i}", True) for i in range(4001)]
        new = [Line(f"n{i}", True) for i in range(4000)]
        with self.assertRaises(InputError) as context:
            lcs_length(old, new)
        self.assertIn("LCS table", str(context.exception))
        self.assertIn(str(MAX_DP_CELLS), str(context.exception))


class BuildScriptTests(unittest.TestCase):
    def test_both_empty(self) -> None:
        self.assertEqual(build_script([], []), [])

    def test_identical_files_are_all_equal(self) -> None:
        old = lines("a\nb\nc\n")
        ops = build_script(old, lines("a\nb\nc\n"))
        self.assertEqual(kinds(ops), "   ")
        self.assertEqual(apply(ops, old), lines("a\nb\nc\n"))

    def test_old_empty_all_inserts(self) -> None:
        ops = build_script([], lines("a\nb\n"))
        self.assertEqual(kinds(ops), "++")
        self.assertEqual([op.line.text for op in ops], ["a", "b"])

    def test_new_empty_all_deletes(self) -> None:
        old = lines("a\nb\n")
        ops = build_script(old, [])
        self.assertEqual(kinds(ops), "--")
        self.assertEqual([op.line.text for op in ops], ["a", "b"])

    def test_single_replaced_line_deletes_then_inserts(self) -> None:
        ops = build_script(lines("a\nb\nc\n"), lines("a\nX\nc\n"))
        self.assertEqual(kinds(ops), " -+ ")
        self.assertEqual([op.line.text for op in ops], ["a", "b", "X", "c"])

    def test_insertion_in_the_middle(self) -> None:
        ops = build_script(lines("a\nb\n"), lines("a\nx\nb\n"))
        self.assertEqual(kinds(ops), " + ")
        self.assertEqual([op.line.text for op in ops], ["a", "x", "b"])

    def test_deletion_in_the_middle(self) -> None:
        ops = build_script(lines("a\nx\nb\n"), lines("a\nb\n"))
        self.assertEqual(kinds(ops), " - ")
        self.assertEqual([op.line.text for op in ops], ["a", "x", "b"])

    def test_insertion_at_the_start(self) -> None:
        ops = build_script(lines("a\n"), lines("x\na\n"))
        self.assertEqual(kinds(ops), "+ ")

    def test_insertion_at_the_end(self) -> None:
        ops = build_script(lines("a\n"), lines("a\nx\n"))
        self.assertEqual(kinds(ops), " +")

    def test_tie_prefers_deletion(self) -> None:
        # Both "a" and "b" could be the common line; the walk deletes first
        # and keeps the later line, so it matches "b".
        ops = build_script(lines("a\nb\n"), lines("b\na\n"))
        self.assertEqual(kinds(ops), "- +")
        self.assertEqual([op.line.text for op in ops], ["a", "b", "a"])

    def test_repeated_lines_keep_a_short_script(self) -> None:
        old = lines("a\na\na\nb\n")
        new = lines("a\na\nb\n")
        ops = build_script(old, new)
        self.assertEqual(apply(ops, old), new)
        # The LCS has length 3, so the script has one deletion and no insert.
        self.assertEqual(kinds(ops), "  - ")
        self.assertEqual(kinds(ops).count("-"), 1)
        self.assertEqual(kinds(ops).count("+"), 0)

    def test_newline_flag_difference_is_a_change(self) -> None:
        old = lines("a\nb\n")
        new = lines("a\nb")
        ops = build_script(old, new)
        self.assertEqual(kinds(ops), " -+")
        self.assertTrue(ops[1].line.newline)
        self.assertFalse(ops[2].line.newline)

    def test_crlf_and_lf_lines_are_equal(self) -> None:
        ops = build_script(lines("a\r\nb\r\n"), lines("a\nb\n"))
        self.assertEqual(kinds(ops), "  ")

    def test_crlf_against_changed_line(self) -> None:
        old = lines("a\r\nb\r\n")
        new = lines("a\r\nc\r\n")
        self.assertEqual(kinds(build_script(old, new)), " -+")

    def test_prefix_and_suffix_are_matched(self) -> None:
        old = lines("p\np\na\ns\ns\n")
        new = lines("p\np\nx\ns\ns\n")
        ops = build_script(old, new)
        self.assertEqual(kinds(ops), "  -+  ")

    def test_prefix_and_suffix_do_not_overlap(self) -> None:
        old = lines("a\na\na\n")
        new = lines("a\na\n")
        ops = build_script(old, new)
        # Prefix matches two lines; the third is deleted.
        self.assertEqual(kinds(ops), "  -")

    def test_common_prefix_absent_suffix_present(self) -> None:
        old = lines("x\na\nb\n")
        new = lines("y\na\nb\n")
        ops = build_script(old, new)
        self.assertEqual(kinds(ops), "-+  ")

    def test_common_prefix_present_suffix_absent(self) -> None:
        old = lines("a\nb\nx\n")
        new = lines("a\nb\ny\n")
        ops = build_script(old, new)
        self.assertEqual(kinds(ops), "  -+")

    def test_completely_different_files(self) -> None:
        old = lines("a\nb\nc\n")
        new = lines("x\ny\nz\n")
        ops = build_script(old, new)
        self.assertEqual(kinds(ops), "---+++")
        self.assertEqual(apply(ops, old), new)

    def test_minimal_script_for_interleaved_changes(self) -> None:
        old = lines("1\n2\n3\n4\n5\n6\n7\n8\n")
        new = lines("1\nX\n3\n4\n5\n6\n7\nY\n")
        ops = build_script(old, new)
        self.assertEqual(kinds(ops).count("-"), 2)
        self.assertEqual(kinds(ops).count("+"), 2)
        self.assertEqual(apply(ops, old), new)

    def test_script_replays_to_the_new_file(self) -> None:
        old = lines("alpha\nbeta\ngamma\ndelta\nepsilon\n")
        new = lines("alpha\nbeta changed\ngamma\ndelta inserted\nepsilon\nzeta\n")
        ops = build_script(old, new)
        self.assertEqual(apply(ops, old), new)

    def test_many_lines_with_a_few_edits(self) -> None:
        old = lines("".join(f"line {i}\n" for i in range(300)))
        changed = [f"line {i}" for i in range(300)]
        changed[10] = "changed 10"
        changed.insert(150, "inserted")
        changed[200] = "changed 200"
        new = [Line(text, True) for text in changed]
        ops = build_script(old, new)
        self.assertEqual(apply(ops, old), new)
        self.assertEqual(kinds(ops).count("-"), 2)
        self.assertEqual(kinds(ops).count("+"), 3)

    def test_too_large_middle_reports_input_error(self) -> None:
        old = [Line(f"old-{i}", True) for i in range(4001)]
        new = [Line(f"new-{i}", True) for i in range(4000)]
        with self.assertRaises(InputError) as context:
            build_script(old, new)
        self.assertEqual(
            str(context.exception),
            "comparison needs an LCS table of 16012002 cells (limit 16000000).",
        )

    def test_prefix_and_suffix_shrink_the_table(self) -> None:
        common = [Line(f"same-{i}", True) for i in range(5000)]
        old = common + [Line("old", True)] + common
        new = common + [Line("new", True)] + common
        ops = build_script(old, new)
        self.assertEqual(kinds(ops).count("-"), 1)
        self.assertEqual(kinds(ops).count("+"), 1)


if __name__ == "__main__":
    unittest.main()
