"""Tests for hunk grouping, header numbers and change totals."""

from __future__ import annotations

import unittest
from typing import List

from unidiff.diffgen import build_summary
from unidiff.lcs import build_script
from unidiff.reader import Line, TextFile, split_lines


def make(name: str, text: str) -> TextFile:
    return TextFile(name, split_lines(text))


def summarize(old_text: str, new_text: str, context: int = 3):
    old = make("old.txt", old_text)
    new = make("new.txt", new_text)
    ops = build_script(old.lines, new.lines)
    return build_summary(old, new, ops, context)


def headers(summary) -> List[str]:
    return [hunk.header() for hunk in summary.hunks]


class SummaryCountsTests(unittest.TestCase):
    def test_identical_files(self) -> None:
        summary = summarize("a\nb\n", "a\nb\n")
        self.assertTrue(summary.identical)
        self.assertEqual((summary.added, summary.removed, summary.unchanged), (0, 0, 2))
        self.assertEqual((summary.old_lines, summary.new_lines), (2, 2))
        self.assertEqual(summary.hunks, [])

    def test_both_empty(self) -> None:
        summary = summarize("", "")
        self.assertTrue(summary.identical)
        self.assertEqual((summary.added, summary.removed, summary.unchanged), (0, 0, 0))
        self.assertEqual(summary.hunks, [])

    def test_replacement_counts(self) -> None:
        summary = summarize("a\nb\nc\n", "a\nX\nc\n")
        self.assertFalse(summary.identical)
        self.assertEqual((summary.added, summary.removed, summary.unchanged), (1, 1, 2))
        self.assertEqual((summary.old_lines, summary.new_lines), (3, 3))

    def test_names_and_context_are_copied(self) -> None:
        summary = summarize("a\n", "b\n", context=5)
        self.assertEqual(summary.old_name, "old.txt")
        self.assertEqual(summary.new_name, "new.txt")
        self.assertEqual(summary.context, 5)

    def test_counts_on_unequal_file_lengths(self) -> None:
        summary = summarize("a\nb\nc\n", "a\nb\nc\nd\ne\n")
        self.assertEqual((summary.old_lines, summary.new_lines), (3, 5))
        self.assertEqual((summary.added, summary.removed, summary.unchanged), (2, 0, 3))

    def test_totals_are_the_sum_of_all_ops(self) -> None:
        summary = summarize(
            "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n",
            "1\nX\n3\n4\n5\n6\n7\n8\nY\n10\n",
            context=1,
        )
        self.assertEqual((summary.added, summary.removed, summary.unchanged), (2, 2, 8))
        self.assertEqual(len(summary.hunks), 2)
        self.assertTrue(
            all(h.added + h.removed > 0 for h in summary.hunks)
        )


class HunkHeaderTests(unittest.TestCase):
    def test_single_replacement_default_context(self) -> None:
        summary = summarize("a\nb\nc\n", "a\nX\nc\n")
        self.assertEqual(headers(summary), ["@@ -1,3 +1,3 @@"])
        hunk = summary.hunks[0]
        self.assertEqual((hunk.added, hunk.removed), (1, 1))

    def test_count_is_always_printed_even_when_one(self) -> None:
        summary = summarize("a\n", "b\n")
        self.assertEqual(headers(summary), ["@@ -1,1 +1,1 @@"])

    def test_insert_into_empty_old_file(self) -> None:
        summary = summarize("", "a\nb\nc\n")
        self.assertEqual(headers(summary), ["@@ -0,0 +1,3 @@"])
        hunk = summary.hunks[0]
        self.assertEqual((hunk.old_start, hunk.old_count), (0, 0))
        self.assertEqual((hunk.new_start, hunk.new_count), (1, 3))
        self.assertEqual((hunk.added, hunk.removed), (3, 0))

    def test_delete_everything_from_old_file(self) -> None:
        summary = summarize("a\nb\n", "")
        self.assertEqual(headers(summary), ["@@ -1,2 +0,0 @@"])
        hunk = summary.hunks[0]
        self.assertEqual((hunk.old_start, hunk.old_count), (1, 2))
        self.assertEqual((hunk.new_start, hunk.new_count), (0, 0))

    def test_append_at_end_of_old_file(self) -> None:
        summary = summarize("a\nb\n", "a\nb\nc\n")
        self.assertEqual(headers(summary), ["@@ -1,2 +1,3 @@"])

    def test_insert_at_start_context_zero(self) -> None:
        summary = summarize("a\n", "x\na\n", context=0)
        self.assertEqual(headers(summary), ["@@ -0,0 +1,1 @@"])
        self.assertEqual(summary.hunks[0].added, 1)

    def test_insert_at_end(self) -> None:
        summary = summarize("a\nb\n", "a\nb\nx\n", context=0)
        self.assertEqual(headers(summary), ["@@ -2,0 +3,1 @@"])

    def test_context_is_clamped_at_file_start(self) -> None:
        summary = summarize("X\nb\n", "Y\nb\n", context=5)
        self.assertEqual(headers(summary), ["@@ -1,2 +1,2 @@"])

    def test_context_is_clamped_at_file_end(self) -> None:
        summary = summarize("a\nb\nc\nd\ne\nX\n", "a\nb\nc\nd\ne\nY\n", context=10)
        self.assertEqual(headers(summary), ["@@ -1,6 +1,6 @@"])

    def test_context_zero_around_a_middle_change(self) -> None:
        summary = summarize("a\nb\nc\nd\ne\n", "a\nb\nX\nd\ne\n", context=0)
        self.assertEqual(headers(summary), ["@@ -3,1 +3,1 @@"])

    def test_context_one_around_a_middle_change(self) -> None:
        summary = summarize("a\nb\nc\nd\ne\nf\n", "a\nb\nX\nd\ne\nf\n", context=1)
        self.assertEqual(headers(summary), ["@@ -2,3 +2,3 @@"])

    def test_context_one_at_start_clamps(self) -> None:
        summary = summarize("a\nb\nc\nd\n", "X\nb\nc\nd\n", context=1)
        self.assertEqual(headers(summary), ["@@ -1,2 +1,2 @@"])

    def test_deletion_in_the_middle_output_numbers(self) -> None:
        summary = summarize("a\nb\nc\nd\ne\n", "a\nb\nd\ne\n", context=1)
        self.assertEqual(headers(summary), ["@@ -2,3 +2,2 @@"])
        hunk = summary.hunks[0]
        self.assertEqual((hunk.old_count, hunk.new_count), (3, 2))


class HunkGroupingTests(unittest.TestCase):
    def test_changes_merge_when_windows_overlap(self) -> None:
        # Changes at lines 2 and 4, context 3: windows overlap.
        summary = summarize("a\nb\nc\nd\ne\nf\n", "a\nB\nc\nD\ne\nf\n")
        self.assertEqual(headers(summary), ["@@ -1,6 +1,6 @@"])

    def test_changes_merge_at_exactly_two_context_lines(self) -> None:
        # Changes at lines 1 and 8 with six unchanged lines between them:
        # windows touch, so GNU diff and this program merge them.
        old = "".join(f"l{i}\n" for i in range(1, 10))
        new_lines = [f"l{i}" for i in range(1, 10)]
        new_lines[0] = "X"
        new_lines[7] = "Y"
        summary = summarize(old, "\n".join(new_lines) + "\n", context=3)
        self.assertEqual(headers(summary), ["@@ -1,9 +1,9 @@"])

    def test_changes_split_with_one_more_unchanged_line(self) -> None:
        # Changes at lines 1 and 9 with seven unchanged lines between them.
        old = "".join(f"l{i}\n" for i in range(1, 11))
        new_lines = [f"l{i}" for i in range(1, 11)]
        new_lines[0] = "X"
        new_lines[8] = "Y"
        summary = summarize(old, "\n".join(new_lines) + "\n", context=3)
        self.assertEqual(headers(summary), ["@@ -1,4 +1,4 @@", "@@ -6,5 +6,5 @@"])
        self.assertEqual(summary.hunks[0].range_start, 0)
        self.assertEqual(summary.hunks[0].range_end, 5)
        self.assertEqual(summary.hunks[1].range_start, 6)
        self.assertEqual(summary.hunks[1].range_end, 12)

    def test_context_one_merge_boundary(self) -> None:
        old = "1\n2\n3\n4\n"
        # Changes at lines 1 and 4: two unchanged lines between them = 2 * 1.
        summary = summarize(old, "X\n2\n3\nY\n", context=1)
        self.assertEqual(headers(summary), ["@@ -1,4 +1,4 @@"])

    def test_context_one_split_boundary(self) -> None:
        old = "1\n2\n3\n4\n5\n"
        summary = summarize(old, "X\n2\n3\n4\nY\n", context=1)
        self.assertEqual(headers(summary), ["@@ -1,2 +1,2 @@", "@@ -4,2 +4,2 @@"])

    def test_context_zero_keeps_separate_changes_apart(self) -> None:
        summary = summarize("a\nb\nc\nd\ne\n", "X\nb\nc\nd\nY\n", context=0)
        self.assertEqual(headers(summary), ["@@ -1,1 +1,1 @@", "@@ -5,1 +5,1 @@"])

    def test_adjacent_changes_merge_with_context_zero(self) -> None:
        # Replace lines 2 and 3 in one go: no equal line between them.
        summary = summarize("a\nb\nc\nd\n", "a\nX\nY\nd\n", context=0)
        self.assertEqual(headers(summary), ["@@ -2,2 +2,2 @@"])

    def test_distant_changes_produce_two_hunks(self) -> None:
        lines = [f"line {i}" for i in range(1, 21)]
        old = "\n".join(lines) + "\n"
        changed = list(lines)
        changed[1] = "changed 2"
        changed[15] = "changed 16"
        summary = summarize(old, "\n".join(changed) + "\n", context=3)
        self.assertEqual(headers(summary), ["@@ -1,5 +1,5 @@", "@@ -13,7 +13,7 @@"])
        self.assertEqual((summary.hunks[0].range_start, summary.hunks[0].range_end), (0, 6))
        self.assertEqual((summary.hunks[1].range_start, summary.hunks[1].range_end), (13, 21))

    def test_three_hunks_count_each_change_once(self) -> None:
        lines = [f"line {i}" for i in range(1, 31)]
        old = "\n".join(lines) + "\n"
        changed = list(lines)
        for index in (0, 12, 24):
            changed[index] = f"changed {index + 1}"
        summary = summarize(old, "\n".join(changed) + "\n", context=2)
        self.assertEqual(len(summary.hunks), 3)
        self.assertEqual(summary.added, 3)
        self.assertEqual(summary.removed, 3)
        self.assertEqual(sum(h.added for h in summary.hunks), 3)
        self.assertEqual(sum(h.removed for h in summary.hunks), 3)

    def test_hunk_ranges_cover_every_change(self) -> None:
        old_text = "".join(f"{i}\n" for i in range(1, 41))
        new_lines = [str(i) for i in range(1, 41)]
        new_lines[2] = "X"
        new_lines[20] = "Y"
        new_lines[38] = "Z"
        summary = summarize(old_text, "\n".join(new_lines) + "\n", context=3)
        old = make("old.txt", old_text)
        new = make("new.txt", "\n".join(new_lines) + "\n")
        ops = build_script(old.lines, new.lines)
        covered = set()
        for hunk in summary.hunks:
            covered.update(range(hunk.range_start, hunk.range_end))
        for index, op in enumerate(ops):
            if op.kind != " ":
                self.assertIn(index, covered)

    def test_maximum_context_covers_whole_file(self) -> None:
        summary = summarize("a\nb\nc\nd\ne\n", "a\nb\nX\nd\ne\n", context=1_000_000)
        self.assertEqual(headers(summary), ["@@ -1,5 +1,5 @@"])


if __name__ == "__main__":
    unittest.main()
