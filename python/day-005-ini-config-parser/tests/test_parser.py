"""The line grammar: sections, pairs, comments, quoting and positional errors."""

from __future__ import annotations

import unittest

from iniconf.errors import IniError
from iniconf.parser import parse_document, split_lines
from iniconf.values import BOOLEAN, DECIMAL, INTEGER, STRING


def assignments(text):
    """The (section, key, kind, text) of every assignment, in file order."""
    document = parse_document(text, "config.ini")
    return [(a.section, a.key, a.value.kind, a.value.text) for a in document.assignments]


def positions(text):
    """The (line, column) of every assignment."""
    document = parse_document(text, "config.ini")
    return [(a.line, a.column) for a in document.assignments]


def message(text, source="config.ini"):
    """The error message *text* raises, with the file name it carries."""
    try:
        parse_document(text, source)
    except IniError as exc:
        return str(exc)
    raise AssertionError("expected an error")


class LineSplitTests(unittest.TestCase):
    def test_lf(self):
        self.assertEqual(split_lines("a\nb"), ["a", "b"])

    def test_crlf(self):
        self.assertEqual(split_lines("a\r\nb"), ["a", "b"])

    def test_bare_cr(self):
        self.assertEqual(split_lines("a\rb"), ["a", "b"])

    def test_mixed_terminators(self):
        self.assertEqual(split_lines("a\r\nb\nc\rd"), ["a", "b", "c", "d"])

    def test_trailing_terminator_does_not_add_a_line(self):
        self.assertEqual(split_lines("a\n"), ["a"])

    def test_double_terminator_adds_an_empty_line(self):
        self.assertEqual(split_lines("a\n\n"), ["a", ""])

    def test_empty_text_has_no_lines(self):
        self.assertEqual(split_lines(""), [])

    def test_line_without_terminator_is_kept(self):
        self.assertEqual(split_lines("a=1"), ["a=1"])

    def test_terminator_only(self):
        self.assertEqual(split_lines("\n"), [""])


class PairTests(unittest.TestCase):
    def test_global_pair(self):
        self.assertEqual(assignments("name = demo"), [("", "name", STRING, "demo")])

    def test_blanks_around_the_pair_are_ignored(self):
        self.assertEqual(
            assignments("\t name \t = \t demo \t "), [("", "name", STRING, "demo")]
        )

    def test_empty_value_is_an_empty_string(self):
        self.assertEqual(assignments("name ="), [("", "name", STRING, "")])
        self.assertEqual(assignments("name =   "), [("", "name", STRING, "")])

    def test_value_may_be_only_a_space_inside_quotes(self):
        self.assertEqual(assignments('name = " "'), [("", "name", STRING, " ")])

    def test_inferred_types_in_one_file(self):
        text = "a = 1\nb = 2.5\nc = true\nd = text"
        self.assertEqual(
            assignments(text),
            [
                ("", "a", INTEGER, "1"),
                ("", "b", DECIMAL, "2.5"),
                ("", "c", BOOLEAN, "true"),
                ("", "d", STRING, "text"),
            ],
        )

    def test_equals_inside_a_value_is_kept(self):
        self.assertEqual(assignments("query = a=b"), [("", "query", STRING, "a=b")])

    def test_hash_inside_a_value_is_kept(self):
        self.assertEqual(assignments("note = #1 rule"), [("", "note", STRING, "#1 rule")])

    def test_semicolon_inside_a_value_is_kept(self):
        self.assertEqual(assignments("note = a;b"), [("", "note", STRING, "a;b")])

    def test_unicode_key_and_value(self):
        self.assertEqual(
            assignments("이름 = 안성호"), [("", "이름", STRING, "안성호")]
        )

    def test_columns_count_code_points(self):
        self.assertEqual(positions("이름 = 1\n  나이 = 2"), [(1, 1), (2, 3)])

    def test_position_of_each_line(self):
        self.assertEqual(positions("a = 1\n\n  b = 2"), [(1, 1), (3, 3)])

    def test_key_may_contain_unicode_and_symbols(self):
        self.assertEqual(assignments("a-b_c$1 = 5"), [("", "a-b_c$1", INTEGER, "5")])

    def test_internal_tab_in_a_bare_value_is_kept(self):
        self.assertEqual(assignments("a = x\ty"), [("", "a", STRING, "x\ty")])


class CommentTests(unittest.TestCase):
    def test_hash_comment(self):
        self.assertEqual(assignments("# a = 1"), [])

    def test_semicolon_comment(self):
        self.assertEqual(assignments("; a = 1"), [])

    def test_indented_comment(self):
        self.assertEqual(assignments("   # a = 1\n\t; b = 2"), [])

    def test_blank_line(self):
        self.assertEqual(assignments("\n   \n\t\n"), [])

    def test_comment_content_is_not_looked_at(self):
        self.assertEqual(assignments("# [unclosed = \"comment"), [])


class SectionTests(unittest.TestCase):
    def test_section_header_switches_section(self):
        text = "a = 1\n[server]\nb = 2"
        self.assertEqual(
            assignments(text),
            [("", "a", INTEGER, "1"), ("server", "b", INTEGER, "2")],
        )

    def test_indented_header(self):
        self.assertEqual(
            assignments("  [server]\n  port = 80"),
            [("server", "port", INTEGER, "80")],
        )

    def test_header_name_is_trimmed(self):
        self.assertEqual(assignments("[  server  ]\nx = 1"), [("server", "x", INTEGER, "1")])

    def test_header_name_may_contain_spaces(self):
        self.assertEqual(
            assignments("[my server]\nx = 1"), [("my server", "x", INTEGER, "1")]
        )

    def test_header_name_may_contain_dots(self):
        self.assertEqual(
            assignments("[db.local]\nhost = x"), [("db.local", "host", STRING, "x")]
        )

    def test_header_name_may_be_unicode(self):
        self.assertEqual(assignments("[설정]\nx = 1"), [("설정", "x", INTEGER, "1")])

    def test_empty_section_holds_nothing(self):
        document = parse_document("[empty]\n[next]\nk = 1", "config.ini")
        self.assertEqual(
            [(a.section, a.key) for a in document.assignments], [("next", "k")]
        )

    def test_keys_before_the_first_header_are_global(self):
        document = parse_document("a = 1\n[s]\nb = 2", "config.ini")
        self.assertEqual(document.assignments[0].section, "")

    def test_missing_closing_bracket(self):
        self.assertEqual(
            message("[server\nx = 1"),
            "config.ini: line 1, column 1: section header is missing its closing ']'.",
        )

    def test_empty_section_name(self):
        self.assertEqual(
            message("[]"), "config.ini: line 1, column 1: section header has an empty name."
        )

    def test_section_name_of_blanks_only(self):
        self.assertEqual(
            message("[   ]"), "config.ini: line 1, column 1: section header has an empty name."
        )

    def test_text_after_a_header(self):
        self.assertEqual(
            message("[server] extra"),
            "config.ini: line 1, column 10: unexpected text after a section header.",
        )

    def test_comment_after_a_header_is_text(self):
        self.assertEqual(
            message("[server] # main"),
            "config.ini: line 1, column 10: unexpected text after a section header.",
        )

    def test_duplicate_section(self):
        self.assertEqual(
            message("[server]\na = 1\n[server]"),
            'config.ini: line 3, column 1: section "server" is already defined.',
        )

    def test_control_character_in_a_section_name(self):
        self.assertEqual(
            message("[ser\x01ver]"),
            "config.ini: line 1, column 5: invalid control character U+0001 in a section name.",
        )

    def test_second_bracket_closes_the_header(self):
        self.assertEqual(
            message("[a]b]"),
            "config.ini: line 1, column 4: unexpected text after a section header.",
        )


class KeyErrorTests(unittest.TestCase):
    def test_missing_equals(self):
        self.assertEqual(
            message("justtext"),
            "config.ini: line 1, column 1: a key/value line needs an '='.",
        )

    def test_missing_equals_on_an_indented_line(self):
        self.assertEqual(
            message("  justtext"),
            "config.ini: line 1, column 3: a key/value line needs an '='.",
        )

    def test_missing_key(self):
        self.assertEqual(
            message(" = 1"), "config.ini: line 1, column 2: missing key before '='."
        )

    def test_whitespace_inside_a_key(self):
        self.assertEqual(
            message("a b = 1"),
            "config.ini: line 1, column 2: whitespace is not allowed inside a key.",
        )

    def test_bracket_in_a_key(self):
        self.assertEqual(
            message("a] = 1"), "config.ini: line 1, column 2: a key must not contain ']'."
        )

    def test_dot_in_a_key(self):
        self.assertEqual(
            message("a.b = 1"), "config.ini: line 1, column 2: a key must not contain '.'."
        )

    def test_control_character_in_a_key(self):
        self.assertEqual(
            message("a\x01b = 1"),
            "config.ini: line 1, column 2: invalid control character U+0001 in a key.",
        )

    def test_duplicate_key_in_a_section(self):
        self.assertEqual(
            message("[s]\nport = 1\nport = 2"),
            'config.ini: line 3, column 1: duplicate key "port" in section "s".',
        )

    def test_duplicate_key_in_the_global_section(self):
        self.assertEqual(
            message("port = 1\nport = 2"),
            'config.ini: line 2, column 1: duplicate key "port" in the global section.',
        )

    def test_same_key_in_two_sections_is_fine(self):
        self.assertEqual(
            assignments("[a]\nk = 1\n[b]\nk = 2"),
            [("a", "k", INTEGER, "1"), ("b", "k", INTEGER, "2")],
        )

    def test_duplicate_key_column_when_indented(self):
        self.assertTrue(
            message("  port = 1\n  port = 2").startswith("config.ini: line 2, column 3:")
        )


class QuotedValueTests(unittest.TestCase):
    def test_double_quoted_text(self):
        self.assertEqual(
            assignments('a = "hello world"'), [("", "a", STRING, "hello world")]
        )

    def test_double_quoted_number_stays_a_string(self):
        self.assertEqual(assignments('a = "123"'), [("", "a", STRING, "123")])

    def test_simple_escapes(self):
        self.assertEqual(
            assignments(r'a = "x\n\ty\\z\"q\0"'),
            [("", "a", STRING, "x\n\ty\\z\"q\0")],
        )

    def test_escaped_apostrophe(self):
        self.assertEqual(assignments(r"a = 'it\'"), [("", "a", STRING, "it\\")])

    def test_unicode_escape(self):
        self.assertEqual(assignments('a = "\\uc548"'), [("", "a", STRING, "안")])

    def test_surrogate_pair_escape(self):
        self.assertEqual(
            assignments('a = "\\ud83d\\ude00"'), [("", "a", STRING, "\U0001F600")]
        )

    def test_single_quoted_text_is_literal(self):
        self.assertEqual(
            assignments(r"path = 'C:\Temp\new'"), [("", "path", STRING, r"C:\Temp\new")]
        )

    def test_single_quoted_value_may_hold_a_double_quote(self):
        self.assertEqual(assignments("a = 'say \"hi\"'"), [("", "a", STRING, 'say "hi"')])

    def test_double_quoted_value_may_hold_an_apostrophe(self):
        self.assertEqual(assignments("a = \"it's\""), [("", "a", STRING, "it's")])

    def test_blank_after_a_closing_quote_is_allowed(self):
        self.assertEqual(assignments('a = "x"   '), [("", "a", STRING, "x")])

    def test_text_after_a_closing_quote(self):
        self.assertEqual(
            message('a = "x" y'),
            "config.ini: line 1, column 9: unexpected text after a closing quote.",
        )

    def test_unterminated_double_quote(self):
        self.assertEqual(
            message('a = "x'),
            "config.ini: line 1, column 5: unterminated string.",
        )

    def test_unterminated_single_quote(self):
        self.assertEqual(
            message("a = 'x"),
            "config.ini: line 1, column 5: unterminated string.",
        )

    def test_unknown_escape(self):
        self.assertEqual(
            message(r'a = "x\qy"'),
            "config.ini: line 1, column 7: unknown escape '\\q'.",
        )

    def test_escape_at_the_end_of_the_line(self):
        self.assertEqual(
            message('a = "x\\'), "config.ini: line 1, column 7: unterminated string."
        )

    def test_unicode_escape_needs_four_digits(self):
        self.assertEqual(
            message('a = "\\u12"'),
            "config.ini: line 1, column 6: an escape needs four hexadecimal digits: '\\uXXXX'.",
        )

    def test_unicode_escape_with_a_non_hex_digit(self):
        self.assertEqual(
            message('a = "\\u12g4"'),
            "config.ini: line 1, column 6: an escape needs four hexadecimal digits: '\\uXXXX'.",
        )

    def test_high_surrogate_needs_a_low_one(self):
        self.assertEqual(
            message('a = "\\ud83d"'),
            "config.ini: line 1, column 6: a high surrogate escape must be followed by a low "
            "surrogate escape.",
        )

    def test_high_surrogate_followed_by_a_plain_escape(self):
        self.assertEqual(
            message('a = "\\ud83d\\u0041"'),
            "config.ini: line 1, column 6: a high surrogate escape must be followed by a low "
            "surrogate escape.",
        )

    def test_lone_low_surrogate(self):
        self.assertEqual(
            message('a = "\\ude00"'),
            "config.ini: line 1, column 6: a low surrogate escape must follow a high "
            "surrogate escape.",
        )

    def test_tab_inside_a_quoted_string_must_be_escaped(self):
        self.assertEqual(
            message('a = "x\ty"'),
            "config.ini: line 1, column 7: invalid control character U+0009 inside a string.",
        )

    def test_control_character_inside_a_single_quoted_string(self):
        self.assertEqual(
            message("a = 'x\x01y'"),
            "config.ini: line 1, column 7: invalid control character U+0001 inside a string.",
        )

    def test_control_character_inside_a_bare_value(self):
        self.assertEqual(
            message("a = x\x01y"),
            "config.ini: line 1, column 6: invalid control character U+0001 inside a value.",
        )

    def test_quote_in_the_middle_of_a_bare_value_is_text(self):
        self.assertEqual(assignments('a = x"y'), [("", "a", STRING, 'x"y')])


class PositionTests(unittest.TestCase):
    def test_position_counts_lines_across_crlf(self):
        self.assertEqual(
            message("a = 1\r\n[b\r\nx = 2"),
            "config.ini: line 2, column 1: section header is missing its closing ']'.",
        )

    def test_position_counts_columns_in_code_points(self):
        self.assertEqual(
            message("이름 = 1\n  이 = 2\n  이 = 3"),
            'config.ini: line 3, column 3: duplicate key "이" in the global section.',
        )

    def test_error_from_the_second_line_reports_line_two(self):
        self.assertEqual(
            message("a = 1\nb c = 2"),
            "config.ini: line 2, column 2: whitespace is not allowed inside a key.",
        )

    def test_another_file_name(self):
        self.assertEqual(
            message("[a\n", "local.ini"),
            "local.ini: line 1, column 1: section header is missing its closing ']'.",
        )


if __name__ == "__main__":
    unittest.main()
