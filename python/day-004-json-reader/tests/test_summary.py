"""The tree summary: counts, depth, longest string and numeric extremes."""

from __future__ import annotations

import unittest

from jsonread.parser import parse_json
from jsonread.summary import PREVIEW_LIMIT, summarize


def summary(text: str, source: str = "doc.json"):
    return summarize(parse_json(text), source)


class CountTests(unittest.TestCase):
    def test_scalar_root(self):
        result = summary("42")
        self.assertEqual(result.root_kind, "number")
        self.assertEqual(result.nodes, 1)
        self.assertEqual(result.counts["number"], 1)

    def test_counts_for_every_kind(self):
        result = summary('{"a": [1, "x", true, null], "b": {"c": false}}')
        self.assertEqual(result.root_kind, "object")
        self.assertEqual(result.nodes, 8)
        self.assertEqual(
            result.counts,
            {"object": 2, "array": 1, "string": 1, "number": 1, "boolean": 2, "null": 1},
        )

    def test_object_keys_are_not_counted_as_strings(self):
        result = summary('{"hello": "world"}')
        self.assertEqual(result.counts["string"], 1)

    def test_empty_object(self):
        result = summary("{}")
        self.assertEqual(result.nodes, 1)
        self.assertEqual(result.depth, 1)

    def test_empty_array(self):
        result = summary("[]")
        self.assertEqual(result.nodes, 1)
        self.assertEqual(result.depth, 1)

    def test_source_is_recorded(self):
        self.assertEqual(summary("1", "samples/a.json").source, "samples/a.json")


class DepthTests(unittest.TestCase):
    def test_scalar_depth_is_one(self):
        self.assertEqual(summary("null").depth, 1)

    def test_one_member(self):
        self.assertEqual(summary('{"a": 1}').depth, 2)

    def test_nested(self):
        self.assertEqual(summary('{"a": [1, {"b": "x"}]}').depth, 4)

    def test_deepest_branch_wins(self):
        self.assertEqual(summary('[[1], [[[2]]], 3]').depth, 5)


class LongestStringTests(unittest.TestCase):
    def test_no_strings(self):
        result = summary("[1, true, null]")
        self.assertIsNone(result.longest_length)
        self.assertIsNone(result.longest_preview)

    def test_picks_the_longest(self):
        result = summary('["a", "abc", "ab"]')
        self.assertEqual(result.longest_length, 3)
        self.assertEqual(result.longest_preview, "abc")

    def test_tie_keeps_first_in_document_order(self):
        result = summary('{"b": "first", "a": "other"}')
        self.assertEqual(result.longest_preview, "first")

    def test_escapes_are_decoded_before_measuring(self):
        result = summary('"a\\u0041b"')
        self.assertEqual(result.longest_length, 3)
        self.assertEqual(result.longest_preview, "aAb")

    def test_surrogate_pair_counts_as_one_code_point(self):
        result = summary('"\\uD83D\\uDE00\\uD83D\\uDE00"')
        self.assertEqual(result.longest_length, 2)
        self.assertEqual(result.longest_preview, "\U0001F600\U0001F600")

    def test_korean_counts_code_points(self):
        result = summary('"안성호"')
        self.assertEqual(result.longest_length, 3)

    def test_empty_string_is_a_string(self):
        result = summary('""')
        self.assertEqual(result.longest_length, 0)
        self.assertEqual(result.longest_preview, "")

    def test_preview_keeps_a_short_string_whole(self):
        text = "a" * PREVIEW_LIMIT
        result = summary('"' + text + '"')
        self.assertEqual(result.longest_preview, text)

    def test_preview_truncates_with_ellipsis(self):
        text = "a" * (PREVIEW_LIMIT + 5)
        result = summary('"' + text + '"')
        self.assertEqual(result.longest_length, PREVIEW_LIMIT + 5)
        self.assertEqual(result.longest_preview, "a" * PREVIEW_LIMIT + "…")

    def test_truncation_counts_code_points(self):
        text = "가" * (PREVIEW_LIMIT + 1)
        result = summary('"' + text + '"')
        self.assertEqual(result.longest_preview, "가" * PREVIEW_LIMIT + "…")


class NumberExtremeTests(unittest.TestCase):
    def test_no_numbers(self):
        result = summary('["a", null]')
        self.assertIsNone(result.min_number)
        self.assertIsNone(result.max_number)

    def test_single_number_is_both(self):
        result = summary("-4.5")
        self.assertEqual(result.min_number, "-4.5")
        self.assertEqual(result.max_number, "-4.5")

    def test_min_and_max_keep_their_literal_text(self):
        result = summary("[10, -2.50, 1e3, 0.5]")
        self.assertEqual(result.min_number, "-2.50")
        self.assertEqual(result.max_number, "1e3")

    def test_comparison_is_numeric_not_lexicographic(self):
        result = summary("[9, 10, 100, 2]")
        self.assertEqual(result.min_number, "2")
        self.assertEqual(result.max_number, "100")

    def test_negative_scale_comparison(self):
        result = summary("[-0.0001, -0.001, -0.01]")
        self.assertEqual(result.min_number, "-0.01")
        self.assertEqual(result.max_number, "-0.0001")

    def test_equal_values_keep_first_literal(self):
        result = summary("[1.0, 1, 1e0]")
        self.assertEqual(result.min_number, "1.0")
        self.assertEqual(result.max_number, "1.0")

    def test_large_exponent(self):
        result = summary("[9.9e399, 1e400]")
        self.assertEqual(result.max_number, "1e400")

    def test_zero_spellings_compare_equal(self):
        result = summary("[-0, 0, 0.0]")
        self.assertEqual(result.min_number, "-0")
        self.assertEqual(result.max_number, "-0")


if __name__ == "__main__":
    unittest.main()
