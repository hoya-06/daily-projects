"""The grammar: every value kind, strictness, positions and escapes."""

from __future__ import annotations

import unittest

from jsonread.errors import JsonError
from jsonread.model import (
    ArrayNode,
    BooleanNode,
    NullNode,
    NumberNode,
    ObjectNode,
    StringNode,
)
from jsonread.parser import MAX_DEPTH, parse_json


def parse(text: str):
    return parse_json(text)


def error(text: str) -> str:
    with unittest.TestCase().assertRaises(JsonError) as context:
        parse_json(text)
    return str(context.exception)


class ScalarTests(unittest.TestCase):
    def test_number_literal_is_kept(self):
        self.assertEqual(parse("123.4500").literal, "123.4500")

    def test_negative_number(self):
        self.assertEqual(parse("-7").literal, "-7")

    def test_zero(self):
        self.assertEqual(parse("0").literal, "0")

    def test_string_is_decoded(self):
        self.assertEqual(parse('"hello"').value, "hello")

    def test_true(self):
        self.assertEqual(parse("true"), BooleanNode(True))

    def test_false(self):
        self.assertEqual(parse("false"), BooleanNode(False))

    def test_null(self):
        self.assertEqual(parse("null"), NullNode())

    def test_surrounding_whitespace(self):
        self.assertEqual(parse(" \t\r\n 42 \r\n\t ").literal, "42")

    def test_empty_input(self):
        self.assertEqual(
            error(""),
            "line 1, column 1: unexpected end of input where a value was expected.",
        )

    def test_whitespace_only_input(self):
        self.assertEqual(
            error(" \n "),
            "line 2, column 2: unexpected end of input where a value was expected.",
        )

    def test_trailing_content(self):
        self.assertEqual(
            error("1 2"),
            "line 1, column 3: unexpected character '2' after the root value.",
        )

    def test_trailing_content_after_string(self):
        self.assertEqual(
            error('"a" x'),
            "line 1, column 5: unexpected character 'x' after the root value.",
        )

    def test_trailing_content_after_true(self):
        self.assertEqual(
            error("truee"),
            "line 1, column 5: unexpected character 'e' after the root value.",
        )

    def test_non_json_whitespace_is_not_whitespace(self):
        self.assertEqual(
            error("\u00a01"),
            "line 1, column 1: expected a value, found '\u00a0'.",
        )

    def test_form_feed_is_not_whitespace(self):
        self.assertEqual(
            error("\x0c1"),
            "line 1, column 1: expected a value, found U+000C.",
        )

    def test_unexpected_character_when_value_expected(self):
        self.assertEqual(
            error('{"a": }'),
            "line 1, column 7: expected a value, found '}'.",
        )

    def test_broken_true(self):
        self.assertEqual(error("tru"), "line 1, column 1: invalid literal: expected 'true'.")

    def test_broken_true_with_character(self):
        self.assertEqual(error("trux"), "line 1, column 1: invalid literal: expected 'true'.")

    def test_broken_false(self):
        self.assertEqual(error("fals"), "line 1, column 1: invalid literal: expected 'false'.")

    def test_broken_null(self):
        self.assertEqual(error("nul"), "line 1, column 1: invalid literal: expected 'null'.")

    def test_true_with_wrong_case(self):
        self.assertEqual(error("True"), "line 1, column 1: expected a value, found 'T'.")


class NumberTests(unittest.TestCase):
    def test_valid_numbers(self):
        for text in ["0", "-0", "1", "-1", "10", "1234567890", "0.5", "-0.5", "1e3",
                     "1E3", "1e+3", "1e-3", "0.0e0", "123.456e-78"]:
            with self.subTest(text=text):
                self.assertEqual(parse(text).literal, text)

    def test_leading_zero(self):
        self.assertEqual(
            error("01"),
            "line 1, column 2: invalid number: leading zeros are not allowed.",
        )

    def test_negative_leading_zero(self):
        self.assertEqual(
            error("-01"),
            "line 1, column 3: invalid number: leading zeros are not allowed.",
        )

    def test_double_zero(self):
        self.assertEqual(
            error("00"),
            "line 1, column 2: invalid number: leading zeros are not allowed.",
        )

    def test_leading_zero_with_fraction(self):
        self.assertEqual(
            error("00.5"),
            "line 1, column 2: invalid number: leading zeros are not allowed.",
        )

    def test_number_starting_with_dot(self):
        self.assertEqual(
            error(".5"),
            "line 1, column 1: invalid number: a number cannot start with '.'.",
        )

    def test_leading_plus(self):
        self.assertEqual(
            error("+1"),
            "line 1, column 1: invalid number: a leading '+' is not allowed.",
        )

    def test_dot_without_fraction_digit(self):
        self.assertEqual(
            error("1."),
            "line 1, column 3: invalid number: expected a digit after the decimal point.",
        )

    def test_dot_followed_by_bracket(self):
        self.assertEqual(
            error("[1.]"),
            "line 1, column 4: invalid number: expected a digit after the decimal point.",
        )

    def test_exponent_without_digits(self):
        self.assertEqual(
            error("1e"),
            "line 1, column 3: invalid number: expected a digit in the exponent.",
        )

    def test_exponent_sign_without_digits(self):
        self.assertEqual(
            error("1e+"),
            "line 1, column 4: invalid number: expected a digit in the exponent.",
        )

    def test_minus_without_digits(self):
        self.assertEqual(
            error("-"),
            "line 1, column 2: invalid number: expected a digit after '-'.",
        )

    def test_minus_followed_by_letter(self):
        self.assertEqual(
            error("-a"),
            "line 1, column 2: invalid number: expected a digit after '-'.",
        )

    def test_unicode_digit_is_not_a_json_digit(self):
        self.assertEqual(
            error("\u0661"),
            "line 1, column 1: expected a value, found '\u0661'.",
        )

    def test_two_numbers_need_a_separator(self):
        self.assertEqual(
            error("[1 2]"),
            "line 1, column 4: expected ',' or ']', found '2'.",
        )

    def test_second_decimal_point_is_after_the_root(self):
        self.assertEqual(
            error("1.2.3"),
            "line 1, column 4: unexpected character '.' after the root value.",
        )


class StringTests(unittest.TestCase):
    def test_empty_string(self):
        self.assertEqual(parse('""').value, "")

    def test_simple_escapes(self):
        self.assertEqual(parse('"\\"\\\\\\/\\b\\f\\n\\r\\t"').value, '"\\/\b\f\n\r\t')

    def test_unicode_escape(self):
        self.assertEqual(parse('"\\u0041\\u00e9"').value, "Aé")

    def test_surrogate_pair(self):
        self.assertEqual(parse('"\\uD83D\\uDE00"').value, "\U0001F600")

    def test_gothic_surrogate_pair(self):
        self.assertEqual(parse('"\\ud834\\udd1e"').value, "\U0001D11E")

    def test_raw_korean(self):
        self.assertEqual(parse('"안성호"').value, "안성호")

    def test_raw_emoji(self):
        self.assertEqual(parse('"😀"').value, "😀")

    def test_escaped_slash(self):
        self.assertEqual(parse('"a\\/b"').value, "a/b")

    def test_unterminated_string(self):
        self.assertEqual(error('"abc'), "line 1, column 5: unterminated string.")

    def test_unterminated_after_backslash(self):
        self.assertEqual(error('"a\\'), "line 1, column 4: unterminated string.")

    def test_newline_in_string_is_rejected(self):
        self.assertEqual(
            error('"a\nb"'),
            "line 1, column 3: control character U+000A must be escaped in a string.",
        )

    def test_tab_in_string_is_rejected(self):
        self.assertEqual(
            error('"\t"'),
            "line 1, column 2: control character U+0009 must be escaped in a string.",
        )

    def test_nul_in_string_is_rejected(self):
        self.assertEqual(
            error('"a\x00b"'),
            "line 1, column 3: control character U+0000 must be escaped in a string.",
        )

    def test_invalid_escape(self):
        self.assertEqual(
            error('"\\x"'),
            "line 1, column 2: invalid escape sequence '\\x'.",
        )

    def test_invalid_escape_control_character(self):
        self.assertEqual(
            error('"\\\n"'),
            "line 1, column 2: invalid escape sequence: backslash followed by U+000A.",
        )

    def test_short_unicode_escape(self):
        self.assertEqual(
            error('"\\u12"'),
            "line 1, column 2: invalid Unicode escape sequence.",
        )

    def test_non_hex_unicode_escape(self):
        self.assertEqual(
            error('"\\u12G4"'),
            "line 1, column 2: invalid Unicode escape sequence.",
        )

    def test_unpaired_high_surrogate(self):
        self.assertEqual(
            error('"\\uD800"'),
            "line 1, column 2: unpaired high surrogate in Unicode escape sequence.",
        )

    def test_high_surrogate_followed_by_normal_escape(self):
        self.assertEqual(
            error('"\\uD800\\u0041"'),
            "line 1, column 2: unpaired high surrogate in Unicode escape sequence.",
        )

    def test_high_surrogate_followed_by_text(self):
        self.assertEqual(
            error('"\\uD800x"'),
            "line 1, column 2: unpaired high surrogate in Unicode escape sequence.",
        )

    def test_high_surrogate_followed_by_two_highs(self):
        self.assertEqual(
            error('"\\uD800\\uD800"'),
            "line 1, column 2: unpaired high surrogate in Unicode escape sequence.",
        )

    def test_low_surrogate_alone(self):
        self.assertEqual(
            error('"\\uDC00"'),
            "line 1, column 2: unpaired low surrogate in Unicode escape sequence.",
        )

    def test_bad_hex_in_low_surrogate(self):
        self.assertEqual(
            error('"\\uD800\\uZZZZ"'),
            "line 1, column 8: invalid Unicode escape sequence.",
        )


class ContainerTests(unittest.TestCase):
    def test_empty_object(self):
        self.assertEqual(parse("{}"), ObjectNode(()))

    def test_empty_array(self):
        self.assertEqual(parse("[]"), ArrayNode(()))

    def test_object_keeps_order(self):
        node = parse('{"b": 2, "a": 1}')
        self.assertEqual([name for name, _ in node.members], ["b", "a"])
        self.assertEqual([value.literal for _, value in node.members], ["2", "1"])

    def test_array_keeps_order(self):
        node = parse("[3, 1, 2]")
        self.assertEqual([element.literal for element in node.elements], ["3", "1", "2"])

    def test_nested_document(self):
        node = parse('{"a": [1, {"b": true}, []]}')
        self.assertIsInstance(node, ObjectNode)
        array = node.members[0][1]
        self.assertIsInstance(array, ArrayNode)
        self.assertEqual(len(array.elements), 3)
        self.assertEqual(array.elements[0], NumberNode("1"))
        self.assertIsInstance(array.elements[1], ObjectNode)
        self.assertEqual(array.elements[2], ArrayNode(()))

    def test_whitespace_between_tokens(self):
        node = parse('{ "a" : [ 1 , 2 ] , "b" : null }')
        self.assertEqual(len(node.members), 2)

    def test_string_keys(self):
        node = parse('{"": 1, "a b": 2, "지점": 3}')
        self.assertEqual([name for name, _ in node.members], ["", "a b", "지점"])

    def test_trailing_comma_in_object(self):
        self.assertEqual(
            error('{"a": 1,}'),
            "line 1, column 9: trailing comma in an object is not allowed.",
        )

    def test_trailing_comma_in_empty_object(self):
        self.assertEqual(
            error("{,}"),
            "line 1, column 2: expected a member name or '}' in the object, found ','.",
        )

    def test_trailing_comma_in_array(self):
        self.assertEqual(
            error("[1,]"),
            "line 1, column 4: trailing comma in an array is not allowed.",
        )

    def test_double_comma_in_array(self):
        self.assertEqual(
            error("[1,,2]"),
            "line 1, column 4: expected a value, found ','.",
        )

    def test_missing_colon(self):
        self.assertEqual(
            error('{"a" 1}'),
            "line 1, column 6: expected ':', found '1'.",
        )

    def test_missing_comma_between_members(self):
        self.assertEqual(
            error('{"a": 1 "b": 2}'),
            "line 1, column 9: expected ',' or '}', found '\"'.",
        )

    def test_missing_comma_between_elements(self):
        self.assertEqual(
            error("[1 2]"),
            "line 1, column 4: expected ',' or ']', found '2'.",
        )

    def test_member_name_must_be_a_string(self):
        self.assertEqual(
            error("{1: 2}"),
            "line 1, column 2: expected a member name or '}' in the object, found '1'.",
        )

    def test_member_name_after_comma_must_be_a_string(self):
        self.assertEqual(
            error('{"a": 1, 2: 3}'),
            "line 1, column 10: expected a member name in the object, found '2'.",
        )

    def test_duplicate_key(self):
        self.assertEqual(
            error('{"a": 1, "a": 2}'),
            'line 1, column 10: duplicate key "a" in the object.',
        )

    def test_duplicate_key_after_escape(self):
        self.assertEqual(
            error('{"\\u0061": 1, "a": 2}'),
            'line 1, column 15: duplicate key "a" in the object.',
        )

    def test_duplicate_key_message_escapes_the_key(self):
        self.assertEqual(
            error('{"a\\"b": 1, "a\\"b": 2}'),
            'line 1, column 13: duplicate key "a\\"b" in the object.',
        )

    def test_object_eof_after_open(self):
        self.assertEqual(error("{"), "line 1, column 2: unexpected end of input in an object.")

    def test_object_eof_after_comma(self):
        self.assertEqual(
            error('{"a": 1,'),
            "line 1, column 9: unexpected end of input in an object.",
        )

    def test_object_eof_expecting_colon(self):
        self.assertEqual(
            error('{"a"'),
            "line 1, column 5: unexpected end of input, expected ':'.",
        )

    def test_object_eof_expecting_value(self):
        self.assertEqual(
            error('{"a":'),
            "line 1, column 6: unexpected end of input where a value was expected.",
        )

    def test_object_eof_expecting_comma_or_close(self):
        self.assertEqual(
            error('{"a": 1'),
            "line 1, column 8: unexpected end of input, expected ',' or '}'.",
        )

    def test_array_eof_after_open(self):
        self.assertEqual(error("["), "line 1, column 2: unexpected end of input in an array.")

    def test_array_eof_after_comma(self):
        self.assertEqual(
            error("[1,"),
            "line 1, column 4: unexpected end of input in an array.",
        )

    def test_array_eof_expecting_comma_or_close(self):
        self.assertEqual(
            error("[1"),
            "line 1, column 3: unexpected end of input, expected ',' or ']'.",
        )

    def test_unexpected_character_in_array(self):
        self.assertEqual(
            error("[1}"),
            "line 1, column 3: expected ',' or ']', found '}'.",
        )


class PositionTests(unittest.TestCase):
    def test_line_and_column_after_lf(self):
        self.assertEqual(
            error('{\n  "a": 1,\n  "b": ?\n}'),
            "line 3, column 8: expected a value, found '?'.",
        )

    def test_crlf_counts_as_one_line_break(self):
        self.assertEqual(
            error('{\r\n  "a": 1,\r\n  "b": ?\r\n}'),
            "line 3, column 8: expected a value, found '?'.",
        )

    def test_bare_cr_counts_as_a_line_break(self):
        self.assertEqual(
            error('{\r  "a": ?\r}'),
            "line 2, column 8: expected a value, found '?'.",
        )

    def test_column_counts_code_points(self):
        self.assertEqual(
            error('{"한글": ?}'),
            "line 1, column 8: expected a value, found '?'.",
        )

    def test_column_counts_astral_code_points_as_one(self):
        self.assertEqual(
            error('{"a😀": ?}'),
            "line 1, column 8: expected a value, found '?'.",
        )

    def test_eof_position_after_newline(self):
        self.assertEqual(
            error("[\n"),
            "line 2, column 1: unexpected end of input in an array.",
        )


class BomAndDepthTests(unittest.TestCase):
    def test_leading_bom_is_ignored(self):
        self.assertEqual(parse("\ufeff[1, 2]"), ArrayNode((NumberNode("1"), NumberNode("2"))))

    def test_two_boms_are_one_too_many(self):
        self.assertEqual(
            error("\ufeff\ufeff1"),
            "line 1, column 1: expected a value, found '\ufeff'.",
        )

    def test_bom_inside_a_string_is_content(self):
        self.assertEqual(parse('"\ufeff"').value, "\ufeff")

    def test_bom_only_is_empty(self):
        self.assertEqual(
            error("\ufeff"),
            "line 1, column 1: unexpected end of input where a value was expected.",
        )

    def test_maximum_depth_is_accepted(self):
        text = "[" * MAX_DEPTH + "]" * MAX_DEPTH
        node = parse(text)
        self.assertIsInstance(node, ArrayNode)

    def test_depth_over_the_limit_is_rejected(self):
        text = "[" * (MAX_DEPTH + 1) + "]" * (MAX_DEPTH + 1)
        self.assertEqual(
            error(text),
            f"line 1, column {MAX_DEPTH + 1}: nesting is too deep (limit {MAX_DEPTH}).",
        )


if __name__ == "__main__":
    unittest.main()
