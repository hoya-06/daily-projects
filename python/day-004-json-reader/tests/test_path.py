"""Path parsing, lookup errors and the selected-value rendering."""

from __future__ import annotations

import unittest

from jsonread.errors import PathLookupError, PathSyntaxError
from jsonread.model import BooleanNode, NullNode, NumberNode, ObjectNode, StringNode
from jsonread.parser import parse_json
from jsonread.path import Index, Key, format_segments, lookup, parse_path
from jsonread.report import render_selected

SAMPLE = (
    '{"user": {"name": "안성호", "tags": ["a", "b"]}, '
    '"items": [{"price": 12.5}, {"price": 3}], "ok": true, "none": null}'
)


def syntax_error(text: str) -> str:
    with unittest.TestCase().assertRaises(PathSyntaxError) as context:
        parse_path(text)
    return str(context.exception)


class ParsePathTests(unittest.TestCase):
    def test_simple_key(self):
        self.assertEqual(parse_path("name"), [Key("name")])

    def test_nested_keys(self):
        self.assertEqual(parse_path("user.name"), [Key("user"), Key("name")])

    def test_index_at_root(self):
        self.assertEqual(parse_path("[2]"), [Index(2)])

    def test_key_then_index(self):
        self.assertEqual(parse_path("items[0].price"), [Key("items"), Index(0), Key("price")])

    def test_consecutive_indexes(self):
        self.assertEqual(parse_path("a[0][1]"), [Key("a"), Index(0), Index(1)])

    def test_index_then_key(self):
        self.assertEqual(parse_path("[0].name"), [Index(0), Key("name")])

    def test_key_may_contain_spaces_and_hangul(self):
        self.assertEqual(parse_path("첫 번째 값"), [Key("첫 번째 값")])

    def test_key_may_contain_quotes(self):
        self.assertEqual(parse_path('a"b'), [Key('a"b')])

    def test_leading_zeros_in_index(self):
        self.assertEqual(parse_path("a[007]"), [Key("a"), Index(7)])

    def test_format_segments_round_trip(self):
        text = "items[0].price"
        self.assertEqual(format_segments(parse_path(text)), text)
        self.assertEqual(format_segments(parse_path("[0].a[1]")), "[0].a[1]")

    def test_empty_path(self):
        self.assertEqual(
            syntax_error(""),
            "invalid path '': the path must not be empty.",
        )

    def test_leading_dot(self):
        self.assertEqual(syntax_error(".a"), "invalid path '.a': empty key at position 1.")

    def test_trailing_dot(self):
        self.assertEqual(syntax_error("a."), "invalid path 'a.': empty key at position 3.")

    def test_double_dot(self):
        self.assertEqual(syntax_error("a..b"), "invalid path 'a..b': empty key at position 3.")

    def test_dot_before_index(self):
        self.assertEqual(syntax_error("a.[0]"), "invalid path 'a.[0]': empty key at position 3.")

    def test_unexpected_close_bracket_at_start(self):
        self.assertEqual(
            syntax_error("]"), "invalid path ']': unexpected ']' at position 1."
        )

    def test_unexpected_close_bracket_after_key(self):
        self.assertEqual(
            syntax_error("a]"), "invalid path 'a]': unexpected ']' at position 2."
        )

    def test_key_immediately_after_index(self):
        self.assertEqual(
            syntax_error("a[0]b"),
            "invalid path 'a[0]b': unexpected 'b' at position 5.",
        )

    def test_unterminated_index_open_only(self):
        self.assertEqual(
            syntax_error("a["),
            "invalid path 'a[': unterminated index at position 2.",
        )

    def test_unterminated_index_digits(self):
        self.assertEqual(
            syntax_error("a[12"),
            "invalid path 'a[12': unterminated index at position 2.",
        )

    def test_empty_index(self):
        self.assertEqual(
            syntax_error("a[]"),
            "invalid path 'a[]': expected a digit at position 3.",
        )

    def test_non_digit_index(self):
        self.assertEqual(
            syntax_error("a[x]"),
            "invalid path 'a[x]': expected a digit at position 3.",
        )

    def test_letter_inside_index(self):
        self.assertEqual(
            syntax_error("a[12x]"),
            "invalid path 'a[12x]': unexpected 'x' in index at position 5.",
        )

    def test_index_too_large(self):
        self.assertEqual(
            syntax_error("a[2147483648]"),
            "invalid path 'a[2147483648]': index is too large at position 3.",
        )

    def test_largest_index_is_accepted(self):
        self.assertEqual(parse_path("a[2147483647]"), [Key("a"), Index(2147483647)])


class LookupTests(unittest.TestCase):
    def setUp(self):
        self.root = parse_json(SAMPLE)

    def find(self, path: str):
        return lookup(self.root, parse_path(path), path)

    def test_root_object_key(self):
        self.assertEqual(self.find("ok"), BooleanNode(True))

    def test_nested_string(self):
        self.assertEqual(self.find("user.name"), StringNode("안성호"))

    def test_array_element(self):
        self.assertEqual(self.find("user.tags[1]"), StringNode("b"))

    def test_number_through_object_in_array(self):
        self.assertEqual(self.find("items[0].price"), NumberNode("12.5"))

    def test_null(self):
        self.assertEqual(self.find("none"), NullNode())

    def test_missing_key(self):
        with self.assertRaises(PathLookupError) as context:
            self.find("user.age")
        self.assertEqual(
            str(context.exception),
            'path \'user.age\': key "age" was not found.',
        )

    def test_key_on_array(self):
        with self.assertRaises(PathLookupError) as context:
            self.find("user.tags.name")
        self.assertEqual(
            str(context.exception),
            'path \'user.tags.name\': cannot look up key "name" on a value of type array.',
        )

    def test_key_on_string(self):
        with self.assertRaises(PathLookupError) as context:
            self.find("user.name.first")
        self.assertEqual(
            str(context.exception),
            'path \'user.name.first\': cannot look up key "first" on a value of type string.',
        )

    def test_index_on_object(self):
        with self.assertRaises(PathLookupError) as context:
            self.find("user[0]")
        self.assertEqual(
            str(context.exception),
            "path 'user[0]': cannot look up index [0] on a value of type object.",
        )

    def test_index_out_of_range(self):
        with self.assertRaises(PathLookupError) as context:
            self.find("items[2]")
        self.assertEqual(
            str(context.exception),
            "path 'items[2]': index 2 is out of range (array length 2).",
        )

    def test_index_out_of_range_on_empty_array(self):
        root = parse_json("[]")
        with self.assertRaises(PathLookupError) as context:
            lookup(root, parse_path("[0]"), "[0]")
        self.assertEqual(
            str(context.exception),
            "path '[0]': index 0 is out of range (array length 0).",
        )

    def test_missing_key_message_quotes_special_characters(self):
        root = parse_json('{"a": 1}')
        with self.assertRaises(PathLookupError) as context:
            lookup(root, parse_path("b\"c"), 'b"c')
        self.assertEqual(
            str(context.exception),
            'path \'b"c\': key "b\\"c" was not found.',
        )


class RenderSelectedTests(unittest.TestCase):
    def setUp(self):
        self.root = parse_json(SAMPLE)

    def render(self, path: str, as_json: bool = False) -> str:
        node = lookup(self.root, parse_path(path), path)
        return render_selected(node, as_json)

    def test_string_prints_decoded_text(self):
        self.assertEqual(self.render("user.name"), "안성호\n")

    def test_number_prints_its_literal(self):
        self.assertEqual(self.render("items[0].price"), "12.5\n")

    def test_boolean_prints_word(self):
        self.assertEqual(self.render("ok"), "true\n")

    def test_null_prints_word(self):
        self.assertEqual(self.render("none"), "null\n")

    def test_object_prints_compact_json(self):
        self.assertEqual(self.render("user"), '{"name":"안성호","tags":["a","b"]}\n')

    def test_array_prints_compact_json(self):
        self.assertEqual(self.render("user.tags"), '["a","b"]\n')

    def test_json_mode_quotes_a_string(self):
        self.assertEqual(self.render("user.name", True), '"안성호"\n')

    def test_json_mode_keeps_a_number_literal(self):
        self.assertEqual(self.render("items[0].price", True), "12.5\n")

    def test_string_with_escape_prints_raw_or_quoted(self):
        root = parse_json('"line\\nbreak"')
        self.assertEqual(render_selected(root, False), "line\nbreak\n")
        self.assertEqual(render_selected(root, True), '"line\\nbreak"\n')

    def test_compact_json_preserves_key_order(self):
        root = parse_json('{"b": 1, "a": 2}')
        self.assertEqual(render_selected(root, False), '{"b":1,"a":2}\n')


if __name__ == "__main__":
    unittest.main()
