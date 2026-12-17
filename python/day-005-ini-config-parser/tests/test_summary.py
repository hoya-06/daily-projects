"""The summary: counts, the longest key and value, and section order."""

from __future__ import annotations

import unittest

from iniconf.config import merge
from iniconf.parser import parse_document
from iniconf.summary import ELLIPSIS, PREVIEW_LIMIT, summarize


def summary(text, *layers):
    documents = [parse_document(layer, f"config{index}.ini")
                 for index, layer in enumerate((text,) + layers, start=1)]
    return summarize(merge(documents))


SAMPLE = """
name = demo
version = 1.4

[server]
host = 0.0.0.0
port = 8080
debug = true

[db]
host = localhost
"""


class CountTests(unittest.TestCase):
    def test_sources(self):
        self.assertEqual(summary("a = 1").sources, ("config1.ini",))

    def test_two_sources_keep_their_order(self):
        self.assertEqual(summary("a = 1", "b = 2").sources,
                         ("config1.ini", "config2.ini"))

    def test_section_count_excludes_the_global_section(self):
        self.assertEqual(summary(SAMPLE).section_count, 2)

    def test_key_count_includes_global_keys(self):
        self.assertEqual(summary(SAMPLE).key_count, 6)

    def test_global_and_section_key_counts(self):
        result = summary(SAMPLE)
        self.assertEqual(result.global_key_count, 2)
        self.assertEqual(result.section_key_count, 4)

    def test_type_counts(self):
        self.assertEqual(summary(SAMPLE).type_counts,
                         {"integer": 1, "decimal": 1, "boolean": 1, "string": 3})

    def test_overrides_are_reported(self):
        self.assertEqual(summary("a = 1", "a = 2").overrides, 1)

    def test_section_list_starts_with_the_global_section(self):
        self.assertEqual(summary(SAMPLE).sections,
                         ((None, 2), ("server", 3), ("db", 1)))

    def test_a_configuration_without_global_keys_has_no_global_entry(self):
        self.assertEqual(summary("[s]\na = 1").sections, (("s", 1),))

    def test_empty_configuration(self):
        result = summary("")
        self.assertEqual(result.section_count, 0)
        self.assertEqual(result.key_count, 0)
        self.assertEqual(result.sections, ())
        self.assertIsNone(result.longest_key)
        self.assertIsNone(result.longest_value)


class LongestKeyTests(unittest.TestCase):
    def test_longest_key_path(self):
        result = summary("a = 1\n[server]\nport = 2")
        self.assertEqual(result.longest_key, "server.port")
        self.assertEqual(result.longest_key_length, 11)

    def test_the_first_key_wins_a_tie(self):
        result = summary("[aa]\nb = 1\n[ab]\na = 2\n[k]\nzzzzzz = 3")
        self.assertEqual(result.longest_key, "k.zzzzzz")

    def test_a_global_key_is_its_own_path(self):
        result = summary("longname = 1\n[s]\na = 2")
        self.assertEqual(result.longest_key, "longname")

    def test_length_counts_code_points(self):
        result = summary("[설정]\n이름 = 1")
        self.assertEqual(result.longest_key, "설정.이름")
        self.assertEqual(result.longest_key_length, 5)

    def test_an_emoji_counts_once(self):
        result = summary("[s]\n😀 = 1")
        self.assertEqual(result.longest_key, "s.😀")
        self.assertEqual(result.longest_key_length, 3)


class LongestValueTests(unittest.TestCase):
    def test_longest_value(self):
        result = summary("a = short\nb = muchlonger")
        self.assertEqual(result.longest_value, "muchlonger")
        self.assertEqual(result.longest_value_length, 10)

    def test_the_first_value_wins_a_tie(self):
        result = summary("a = abc\nb = xyz")
        self.assertEqual(result.longest_value, "abc")

    def test_quoted_text_is_measured_decoded(self):
        result = summary('a = "a\\tb"')
        self.assertEqual(result.longest_value, "a\tb")
        self.assertEqual(result.longest_value_length, 3)

    def test_an_empty_value_is_measured_as_zero(self):
        result = summary("a =")
        self.assertEqual(result.longest_value, "")
        self.assertEqual(result.longest_value_length, 0)

    def test_an_override_changes_the_longest_value(self):
        result = summary("a = longvalue", "a = x")
        self.assertEqual(result.longest_value, "x")


class PreviewTests(unittest.TestCase):
    def test_short_text_is_not_cut(self):
        from iniconf.summary import preview

        self.assertEqual(preview("abc"), "abc")

    def test_text_at_the_limit_is_not_cut(self):
        from iniconf.summary import preview

        self.assertEqual(preview("x" * PREVIEW_LIMIT), "x" * PREVIEW_LIMIT)

    def test_long_text_is_cut_with_an_ellipsis(self):
        from iniconf.summary import preview

        self.assertEqual(preview("x" * (PREVIEW_LIMIT + 1)),
                         "x" * PREVIEW_LIMIT + ELLIPSIS)

    def test_the_limit_is_thirty_two(self):
        self.assertEqual(PREVIEW_LIMIT, 32)
        self.assertEqual(ELLIPSIS, "…")


if __name__ == "__main__":
    unittest.main()
