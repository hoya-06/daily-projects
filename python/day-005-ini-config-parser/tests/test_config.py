"""Merging layers: which value wins, and where a key keeps its place."""

from __future__ import annotations

import unittest

from iniconf.config import Config, merge, type_counts
from iniconf.parser import parse_document
from iniconf.summary import key_path
from iniconf.values import BOOLEAN, INTEGER, STRING


def merged(*texts):
    """Merges documents built from *texts*, naming them config1.ini, ..."""
    documents = [
        parse_document(text, f"config{index}.ini")
        for index, text in enumerate(texts, start=1)
    ]
    return merge(documents)


def view(config):
    """The merged configuration as (section, key, text) triples in report order."""
    return [(section, key.name, key.value.text) for section, key in config.keys()]


class SingleLayerTests(unittest.TestCase):
    def test_sources_are_recorded(self):
        config = merged("a = 1", "b = 2")
        self.assertEqual(config.sources, ["config1.ini", "config2.ini"])

    def test_keys_keep_file_order(self):
        self.assertEqual(view(merged("b = 2\na = 1")), [("", "b", "2"), ("", "a", "1")])

    def test_section_order_follows_first_appearance(self):
        config = merged("[z]\nk = 1\n[a]\nk = 2\n[m]\nk = 3")
        self.assertEqual([section.name for section in config.named_sections()],
                         ["z", "a", "m"])

    def test_key_count(self):
        self.assertEqual(merged("[a]\nx = 1\ny = 2\n[b]\nz = 3").key_count(), 3)

    def test_empty_configuration(self):
        config = merged("")
        self.assertEqual(config.keys(), [])
        self.assertEqual(config.key_count(), 0)
        self.assertEqual(config.sections, [])

    def test_section_without_keys_does_not_exist(self):
        config = merged("[empty]\n")
        self.assertIsNone(config.section("empty"))
        self.assertEqual(config.named_sections(), [])

    def test_global_section_is_unnamed(self):
        config = merged("a = 1")
        self.assertIsNotNone(config.section(""))
        self.assertIsNone(config.section("global"))

    def test_section_names_may_contain_dots(self):
        config = merged("[db.local]\nhost = x")
        self.assertIsNotNone(config.section("db.local"))

    def test_find_returns_the_key(self):
        config = merged("[a]\nx = 1")
        section = config.section("a")
        self.assertEqual(section.find("x").value.text, "1")
        self.assertIsNone(section.find("y"))

    def test_ordered_sections_puts_global_first(self):
        config = merged("[a]\nx = 1\ny = 2")
        self.assertEqual(config.ordered_sections()[0].name, "a")
        config = merged("g = 0\n[a]\nx = 1")
        self.assertEqual(config.ordered_sections()[0].name, "")


class OverrideTests(unittest.TestCase):
    def test_a_later_layer_replaces_the_value(self):
        config = merged("[server]\nport = 8080", "[server]\nport = 9090")
        self.assertEqual(view(config), [("server", "port", "9090")])

    def test_overrides_are_counted(self):
        self.assertEqual(merged("a = 1", "a = 2").overrides, 2 - 1)

    def test_each_replacement_counts_once(self):
        config = merged("a = 1", "a = 2", "a = 3")
        self.assertEqual(config.overrides, 2)

    def test_a_new_key_is_not_an_override(self):
        self.assertEqual(merged("a = 1", "b = 2").overrides, 0)

    def test_an_overridden_key_keeps_its_place(self):
        config = merged("[s]\na = 1\nb = 2", "[s]\nb = 9\nc = 3")
        self.assertEqual(view(config), [("s", "a", "1"), ("s", "b", "9"), ("s", "c", "3")])

    def test_a_later_layer_can_add_a_section(self):
        config = merged("[a]\nx = 1", "[b]\ny = 2")
        self.assertEqual([section.name for section in config.named_sections()], ["a", "b"])

    def test_a_later_layer_can_add_global_keys(self):
        config = merged("[a]\nx = 1", "g = 2")
        self.assertEqual(view(config), [("", "g", "2"), ("a", "x", "1")])
        self.assertEqual(config.ordered_sections()[0].name, "")

    def test_the_type_can_change_between_layers(self):
        config = merged("a = 1", "a = true")
        self.assertEqual(config.section("").find("a").value.kind, BOOLEAN)

    def test_three_layers_keep_the_last_value(self):
        config = merged("a = one", "a = two", "b = three")
        self.assertEqual(view(config), [("", "a", "two"), ("", "b", "three")])
        self.assertEqual(config.overrides, 1)

    def test_the_same_file_twice_overrides_itself(self):
        config = merged("a = 1", "a = 1")
        self.assertEqual(config.overrides, 1)


class TypeCountTests(unittest.TestCase):
    def test_counts_by_kind(self):
        config = merged("a = 1\nb = 2.5\nc = true")
        self.assertEqual(type_counts(config), {
            "integer": 1, "decimal": 1, "boolean": 1, "string": 0,
        })

    def test_an_override_changes_the_counted_kind(self):
        config = merged("a = 1", "a = text")
        self.assertEqual(type_counts(config),
                         {"integer": 0, "decimal": 0, "boolean": 0, "string": 1})

    def test_empty_configuration_counts_zero(self):
        self.assertEqual(type_counts(merged("")),
                         {"integer": 0, "decimal": 0, "boolean": 0, "string": 0})


class KeyPathTests(unittest.TestCase):
    def test_global_key_path_is_the_key(self):
        self.assertEqual(key_path("", "port"), "port")

    def test_section_key_path_joins_with_a_dot(self):
        self.assertEqual(key_path("server", "port"), "server.port")

    def test_section_names_with_dots_show_both(self):
        self.assertEqual(key_path("db.local", "host"), "db.local.host")


class ConfigApiTests(unittest.TestCase):
    def test_require_creates_once(self):
        config = Config()
        first = config.require("s")
        second = config.require("s")
        self.assertIs(first, second)
        self.assertEqual(len(config.sections), 1)

    def test_set_adds_then_replaces(self):
        config = merged("")
        section = config.require("s")
        section.set("k", parse_document("k = 1", "x").assignments[0].value)
        section.set("k", parse_document("k = 2", "x").assignments[0].value)
        self.assertEqual(len(section), 2 - 1)
        self.assertEqual(section.find("k").value.kind, INTEGER)

    def test_string_values_keep_their_text(self):
        config = merged('a = "007"')
        self.assertEqual(config.section("").find("a").value.kind, STRING)


if __name__ == "__main__":
    unittest.main()
