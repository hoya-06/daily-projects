"""Tests for textstats.frequency."""

import unittest

from textstats.frequency import WordFrequency, case_fold, count_frequencies, limit


class CountFrequencyTests(unittest.TestCase):
    def test_counts_are_ranked_by_frequency(self):
        result = count_frequencies(["b", "a", "a", "c", "a", "b"])
        self.assertEqual(result, [WordFrequency("a", 3), WordFrequency("b", 2), WordFrequency("c", 1)])

    def test_ties_are_ordered_by_word(self):
        result = count_frequencies(["pear", "apple", "fig", "apple", "fig", "pear"])
        self.assertEqual([item.word for item in result], ["apple", "fig", "pear"])

    def test_uppercase_sorts_before_lowercase(self):
        # Code point order: 'B' (0x42) sorts before 'a' (0x61).
        result = count_frequencies(["a", "B"])
        self.assertEqual([item.word for item in result], ["B", "a"])

    def test_case_sensitive_by_default(self):
        result = count_frequencies(["The", "the", "the"])
        self.assertEqual(result, [WordFrequency("the", 2), WordFrequency("The", 1)])

    def test_ignore_case_merges_forms(self):
        result = count_frequencies(["The", "the", "THE", "cat"], ignore_case=True)
        self.assertEqual(result, [WordFrequency("the", 3), WordFrequency("cat", 1)])

    def test_ignore_case_lowercases_korean_without_change(self):
        result = count_frequencies(["안녕", "안녕"], ignore_case=True)
        self.assertEqual(result, [WordFrequency("안녕", 2)])

    def test_empty_token_list(self):
        self.assertEqual(count_frequencies([]), [])

    def test_case_fold(self):
        self.assertEqual(case_fold("MiXeD"), "mixed")


class LimitTests(unittest.TestCase):
    def setUp(self):
        self.frequencies = count_frequencies(["a", "a", "b", "c", "d"])

    def test_limit_takes_the_best(self):
        self.assertEqual([item.word for item in limit(self.frequencies, 2)], ["a", "b"])

    def test_limit_larger_than_available(self):
        self.assertEqual(len(limit(self.frequencies, 99)), 4)

    def test_limit_returns_a_copy(self):
        result = limit(self.frequencies, 4)
        result.clear()
        self.assertEqual(len(self.frequencies), 4)


if __name__ == "__main__":
    unittest.main()
