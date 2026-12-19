"""Tests for the diff, stats and JSON renderers."""

from __future__ import annotations

import json
import unittest

from unidiff.diffgen import build_summary
from unidiff.lcs import build_script
from unidiff.reader import TextFile, split_lines
from unidiff.report import json_quote, render_diff, render_json, render_stats


def report(old_text: str, new_text: str, context: int = 3, old_name: str = "old.txt", new_name: str = "new.txt"):
    old = TextFile(old_name, split_lines(old_text))
    new = TextFile(new_name, split_lines(new_text))
    ops = build_script(old.lines, new.lines)
    summary = build_summary(old, new, ops, context)
    return summary, ops


class JsonQuoteTests(unittest.TestCase):
    def test_plain_ascii(self) -> None:
        self.assertEqual(json_quote("hello"), '"hello"')

    def test_quotes_and_backslash(self) -> None:
        self.assertEqual(json_quote('a"b\\c'), '"a\\"b\\\\c"')

    def test_control_escapes(self) -> None:
        self.assertEqual(
            json_quote("\n\r\t\b\f\x01"),
            '"\\n\\r\\t\\b\\f\\u0001"',
        )

    def test_korean_and_emoji_stay_readable(self) -> None:
        self.assertEqual(json_quote("안녕🌟"), '"안녕🌟"')

    def test_empty_string(self) -> None:
        self.assertEqual(json_quote(""), '""')


class RenderDiffTests(unittest.TestCase):
    def test_identical_files_render_nothing(self) -> None:
        summary, ops = report("a\nb\n", "a\nb\n")
        self.assertEqual(render_diff(summary, ops), "")

    def test_both_empty_render_nothing(self) -> None:
        summary, ops = report("", "")
        self.assertEqual(render_diff(summary, ops), "")

    def test_single_replacement(self) -> None:
        summary, ops = report("a\nb\nc\n", "a\nX\nc\n")
        self.assertEqual(
            render_diff(summary, ops),
            "--- old.txt\n"
            "+++ new.txt\n"
            "@@ -1,3 +1,3 @@\n"
            " a\n"
            "-b\n"
            "+X\n"
            " c\n",
        )

    def test_insert_into_empty_file(self) -> None:
        summary, ops = report("", "a\nb\n")
        self.assertEqual(
            render_diff(summary, ops),
            "--- old.txt\n+++ new.txt\n@@ -0,0 +1,2 @@\n+a\n+b\n",
        )

    def test_custom_names_in_header(self) -> None:
        summary, ops = report(
            "a\n", "b\n", old_name="samples/이전.txt", new_name="<stdin>"
        )
        self.assertTrue(
            render_diff(summary, ops).startswith(
                "--- samples/이전.txt\n+++ <stdin>\n"
            )
        )

    def test_no_newline_marker_on_removed_line(self) -> None:
        summary, ops = report("a\nb", "a\nc")
        self.assertEqual(
            render_diff(summary, ops),
            "--- old.txt\n"
            "+++ new.txt\n"
            "@@ -1,2 +1,2 @@\n"
            " a\n"
            "-b\n"
            "\\ No newline at end of file\n"
            "+c\n"
            "\\ No newline at end of file\n",
        )

    def test_no_newline_marker_on_added_line_only(self) -> None:
        summary, ops = report("a\n", "a\nb")
        self.assertEqual(
            render_diff(summary, ops),
            "--- old.txt\n"
            "+++ new.txt\n"
            "@@ -1,1 +1,2 @@\n"
            " a\n"
            "+b\n"
            "\\ No newline at end of file\n",
        )

    def test_newline_added_to_last_line(self) -> None:
        summary, ops = report("a\nb", "a\nb\n")
        self.assertEqual(
            render_diff(summary, ops),
            "--- old.txt\n"
            "+++ new.txt\n"
            "@@ -1,2 +1,2 @@\n"
            " a\n"
            "-b\n"
            "\\ No newline at end of file\n"
            "+b\n",
        )

    def test_no_newline_marker_on_equal_context_line(self) -> None:
        # The last line is unchanged except that both files share the flag.
        summary, ops = report("x\na", "y\na")
        self.assertEqual(
            render_diff(summary, ops),
            "--- old.txt\n"
            "+++ new.txt\n"
            "@@ -1,2 +1,2 @@\n"
            "-x\n"
            "+y\n"
            " a\n"
            "\\ No newline at end of file\n",
        )

    def test_two_hunks_are_printed_in_order(self) -> None:
        lines = [f"l{i}" for i in range(1, 13)]
        old_text = "\n".join(lines) + "\n"
        changed = list(lines)
        changed[0] = "X"
        changed[11] = "Y"
        summary, ops = report(old_text, "\n".join(changed) + "\n", context=1)
        diff = render_diff(summary, ops)
        self.assertIn("@@ -1,2 +1,2 @@\n-l1\n+X\n l2\n", diff)
        self.assertIn("@@ -11,2 +11,2 @@\n l11\n-l12\n+Y\n", diff)
        self.assertEqual(diff.count("@@"), 4)

    def test_korean_content_kept(self) -> None:
        summary, ops = report("안녕\n", "반가워\n")
        self.assertIn("+반가워\n", render_diff(summary, ops))

    def test_output_always_uses_lf(self) -> None:
        summary, ops = report("a\r\nb\r\n", "a\r\nc\r\n")
        diff = render_diff(summary, ops)
        self.assertNotIn("\r", diff)


class RenderStatsTests(unittest.TestCase):
    def test_stats_layout(self) -> None:
        summary, _ = report("a\nb\nc\n", "a\nX\nc\n")
        self.assertEqual(
            render_stats(summary),
            "old           old.txt\n"
            "new           new.txt\n"
            "identical     no\n"
            "context       3\n"
            "oldLines      3\n"
            "newLines      3\n"
            "added         1\n"
            "removed       1\n"
            "unchanged     2\n"
            "hunks         1\n"
            "  hunk 1  @@ -1,3 +1,3 @@  added 1 removed 1\n",
        )

    def test_stats_for_identical_files(self) -> None:
        summary, _ = report("a\nb\n", "a\nb\n")
        self.assertEqual(
            render_stats(summary),
            "old           old.txt\n"
            "new           new.txt\n"
            "identical     yes\n"
            "context       3\n"
            "oldLines      2\n"
            "newLines      2\n"
            "added         0\n"
            "removed       0\n"
            "unchanged     2\n"
            "hunks         0\n",
        )

    def test_stats_lists_every_hunk_numbered_from_one(self) -> None:
        lines = [f"l{i}" for i in range(1, 14)]
        old_text = "\n".join(lines) + "\n"
        changed = list(lines)
        changed[0] = "X"
        changed[12] = "Y"
        summary, _ = report(old_text, "\n".join(changed) + "\n", context=1)
        stats = render_stats(summary)
        self.assertIn("  hunk 1  @@ -1,2 +1,2 @@  added 1 removed 1\n", stats)
        self.assertIn("  hunk 2  @@ -12,2 +12,2 @@  added 1 removed 1\n", stats)

    def test_stats_counts_are_independent_of_context(self) -> None:
        _, _ = report("a\n", "b\n")
        summary0, _ = report("a\nb\nc\nd\ne\n", "a\nX\nc\nd\nY\n", context=0)
        summary2, _ = report("a\nb\nc\nd\ne\n", "a\nX\nc\nd\nY\n", context=2)
        self.assertIn("context       0\n", render_stats(summary0))
        self.assertIn("context       2\n", render_stats(summary2))
        self.assertEqual((summary0.added, summary0.removed, summary0.unchanged), (2, 2, 3))
        self.assertEqual((summary2.added, summary2.removed, summary2.unchanged), (2, 2, 3))


class RenderJsonTests(unittest.TestCase):
    def test_json_for_replacement_parses(self) -> None:
        summary, _ = report("a\nb\nc\n", "a\nX\nc\n")
        document = json.loads(render_json(summary))
        self.assertEqual(document["old"], "old.txt")
        self.assertEqual(document["new"], "new.txt")
        self.assertFalse(document["identical"])
        self.assertEqual(document["context"], 3)
        self.assertEqual(document["oldLines"], 3)
        self.assertEqual(document["newLines"], 3)
        self.assertEqual(document["added"], 1)
        self.assertEqual(document["removed"], 1)
        self.assertEqual(document["unchanged"], 2)
        self.assertEqual(document["hunkCount"], 1)
        self.assertEqual(
            document["hunks"],
            [
                {
                    "oldStart": 1,
                    "oldCount": 3,
                    "newStart": 1,
                    "newCount": 3,
                    "added": 1,
                    "removed": 1,
                }
            ],
        )

    def test_json_exact_layout(self) -> None:
        summary, _ = report("a\n", "b\n")
        self.assertEqual(
            render_json(summary),
            "{\n"
            '  "old": "old.txt",\n'
            '  "new": "new.txt",\n'
            '  "identical": false,\n'
            '  "context": 3,\n'
            '  "oldLines": 1,\n'
            '  "newLines": 1,\n'
            '  "added": 1,\n'
            '  "removed": 1,\n'
            '  "unchanged": 0,\n'
            '  "hunkCount": 1,\n'
            '  "hunks": [\n'
            "    {\n"
            '      "oldStart": 1,\n'
            '      "oldCount": 1,\n'
            '      "newStart": 1,\n'
            '      "newCount": 1,\n'
            '      "added": 1,\n'
            '      "removed": 1\n'
            "    }\n"
            "  ]\n"
            "}\n",
        )

    def test_json_identical_files_have_empty_hunk_list(self) -> None:
        summary, _ = report("a\n", "a\n")
        text = render_json(summary)
        self.assertIn('  "identical": true,\n', text)
        self.assertIn('  "hunkCount": 0,\n', text)
        self.assertIn('  "hunks": []\n', text)
        document = json.loads(text)
        self.assertEqual(document["hunks"], [])
        self.assertTrue(document["identical"])

    def test_json_escapes_names_and_keeps_korean(self) -> None:
        summary, _ = report("a\n", "b\n", old_name='옛 "이름".txt', new_name="새\\파일.txt")
        document = json.loads(render_json(summary))
        self.assertEqual(document["old"], '옛 "이름".txt')
        self.assertEqual(document["new"], "새\\파일.txt")
        self.assertIn("옛", render_json(summary))

    def test_json_multiple_hunks(self) -> None:
        lines = [f"l{i}" for i in range(1, 14)]
        old_text = "\n".join(lines) + "\n"
        changed = list(lines)
        changed[0] = "X"
        changed[12] = "Y"
        summary, _ = report(old_text, "\n".join(changed) + "\n", context=1)
        document = json.loads(render_json(summary))
        self.assertEqual(document["hunkCount"], 2)
        self.assertEqual(len(document["hunks"]), 2)
        self.assertEqual(document["hunks"][0]["oldStart"], 1)
        self.assertEqual(document["hunks"][1]["oldStart"], 12)


if __name__ == "__main__":
    unittest.main()
