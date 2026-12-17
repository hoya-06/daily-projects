"""The --get query: its grammar, how a dotted query is split, and its lookups."""

from __future__ import annotations

import unittest

from iniconf.config import merge
from iniconf.errors import QueryLookupError, QuerySyntaxError
from iniconf.parser import parse_document
from iniconf.query import check_query, resolve, split_query


SAMPLE = """
name = demo
[server]
port = 8080
host = 0.0.0.0

[db.local]
host = localhost

[db]
host = shadowed
"""


def config(text=SAMPLE):
    return merge([parse_document(text, "config.ini")])


def error(text, source=SAMPLE):
    try:
        resolve(config(source), text)
    except QueryLookupError as exc:
        return str(exc)
    raise AssertionError("expected a lookup error")


class GrammarTests(unittest.TestCase):
    def test_a_bare_key_is_a_query(self):
        check_query("name")

    def test_a_section_key_query_is_a_query(self):
        check_query("server.port")

    def test_a_leading_dot_is_a_query(self):
        check_query(".name")

    def test_a_query_with_many_dots_is_a_query(self):
        check_query("a.b.c.d")

    def test_empty_query(self):
        with self.assertRaises(QuerySyntaxError) as caught:
            check_query("")
        self.assertEqual(str(caught.exception),
                         "invalid query '': a query must not be empty.")

    def test_trailing_dot(self):
        with self.assertRaises(QuerySyntaxError) as caught:
            check_query("server.")
        self.assertEqual(
            str(caught.exception),
            "invalid query 'server.': a key name is missing after the last '.'.",
        )

    def test_double_dot(self):
        with self.assertRaises(QuerySyntaxError) as caught:
            check_query("a..b")
        self.assertEqual(
            str(caught.exception),
            "invalid query 'a..b': a section or key name is missing between two dots.",
        )

    def test_a_leading_double_dot_is_rejected(self):
        with self.assertRaises(QuerySyntaxError):
            check_query("..name")

    def test_a_single_dot_is_rejected(self):
        with self.assertRaises(QuerySyntaxError):
            check_query(".")


class SplitTests(unittest.TestCase):
    def test_bare_key_is_global(self):
        self.assertEqual(split_query(config(), "name"), ("", "name"))

    def test_section_and_key(self):
        self.assertEqual(split_query(config(), "server.port"), ("server", "port"))

    def test_leading_dot_means_global(self):
        self.assertEqual(split_query(config(), ".name"), ("", "name"))

    def test_the_longest_section_prefix_wins(self):
        self.assertEqual(split_query(config(), "db.local.host"), ("db.local", "host"))

    def test_a_shorter_section_prefix_is_used_when_it_is_the_better_match(self):
        self.assertEqual(split_query(config(), "db.host"), ("db", "host"))

    def test_an_unknown_section_falls_back_to_the_first_dot(self):
        self.assertEqual(split_query(config(), "nope.key.more"), ("nope", "key.more"))


class LookupTests(unittest.TestCase):
    def test_global_value(self):
        self.assertEqual(resolve(config(), "name").text, "demo")

    def test_global_value_with_a_leading_dot(self):
        self.assertEqual(resolve(config(), ".name").text, "demo")

    def test_section_value(self):
        self.assertEqual(resolve(config(), "server.port").text, "8080")

    def test_value_type_is_kept(self):
        self.assertEqual(resolve(config(), "server.port").kind, "integer")

    def test_section_named_with_dots(self):
        self.assertEqual(resolve(config(), "db.local.host").text, "localhost")

    def test_section_named_with_dots_is_preferred_over_a_short_one(self):
        self.assertEqual(resolve(config(), "db.host").text, "shadowed")

    def test_missing_key_names_the_section(self):
        self.assertEqual(
            error("server.nope"),
            'query \'server.nope\': section "server" has no key "nope".',
        )

    def test_missing_global_key(self):
        self.assertEqual(
            error("nope"),
            'query \'nope\': the global section has no key "nope".',
        )

    def test_missing_section(self):
        self.assertEqual(
            error("nope.key"),
            'query \'nope.key\': no section named "nope".',
        )

    def test_missing_section_with_nested_name(self):
        self.assertEqual(
            error("nope.key.more"),
            'query \'nope.key.more\': no section named "nope".',
        )

    def test_no_global_keys(self):
        self.assertEqual(
            error(".name", "[server]\nport = 1"),
            "query '.name': there are no global keys.",
        )

    def test_empty_configuration(self):
        self.assertEqual(
            error("name", ""), "query 'name': there are no global keys."
        )


if __name__ == "__main__":
    unittest.main()
