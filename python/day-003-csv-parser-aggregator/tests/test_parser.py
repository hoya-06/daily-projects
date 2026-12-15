"""The parser rules: what a record is, what a field is, what is an error."""

from __future__ import annotations

import unittest

from csvagg.errors import CsvError
from csvagg.parser import Table, parse_csv


def rows(text: str, delimiter: str = ","):
    return list(parse_csv(text, delimiter).rows)


class EmptyAndPlainDocuments(unittest.TestCase):
    def test_empty_text_is_an_error(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("")
        self.assertEqual(str(caught.exception), "input is empty: no header row.")

    def test_header_only_without_newline(self):
        table = parse_csv("a,b,c")
        self.assertEqual(table.header, ("a", "b", "c"))
        self.assertEqual(table.rows, ())

    def test_header_only_with_newline(self):
        table = parse_csv("a,b,c\n")
        self.assertEqual(table.header, ("a", "b", "c"))
        self.assertEqual(table.rows, ())

    def test_table_width(self):
        self.assertEqual(parse_csv("a,b\n1,2\n").width, 2)

    def test_one_row(self):
        self.assertEqual(rows("a,b\n1,2\n"), [("1", "2")])

    def test_many_rows(self):
        self.assertEqual(rows("a\n1\n2\n3\n"), [("1",), ("2",), ("3",)])

    def test_fields_keep_their_spaces(self):
        self.assertEqual(rows("a,b\n x , y \n"), [(" x ", " y ")])

    def test_single_column_header(self):
        self.assertEqual(parse_csv("name\nAda\n").header, ("name",))


class LineEndings(unittest.TestCase):
    def test_crlf(self):
        self.assertEqual(rows("a,b\r\n1,2\r\n"), [("1", "2")])

    def test_bare_cr(self):
        self.assertEqual(rows("a,b\r1,2\r"), [("1", "2")])

    def test_mixed_endings(self):
        self.assertEqual(rows("a\r\n1\r2\n3\n"), [("1",), ("2",), ("3",)])

    def test_trailing_newline_opens_no_record(self):
        self.assertEqual(parse_csv("a\n1\n").rows, (("1",),))

    def test_blank_line_is_a_record_with_one_empty_field(self):
        table = parse_csv("a\n1\n\n2\n")
        self.assertEqual(table.rows, (("1",), ("",), ("2",)))

    def test_two_final_newlines(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("a,b\n1,2\n\n")
        self.assertEqual(
            str(caught.exception),
            "line 3: this record has 1 field, but the header has 2.",
        )


class QuotedFields(unittest.TestCase):
    def test_quoted_field_with_delimiter(self):
        self.assertEqual(rows('a,b\n"x,y",2\n'), [("x,y", "2")])

    def test_escaped_quote(self):
        self.assertEqual(rows('a\n"x""y"\n'), [('x"y',)])

    def test_only_an_escaped_quote(self):
        self.assertEqual(rows('a\n""""\n'), [('"',)])

    def test_leading_and_trailing_escaped_quotes(self):
        self.assertEqual(rows('a\n"""x"""\n'), [('"x"',)])

    def test_empty_quoted_field(self):
        self.assertEqual(rows('a,b\n"",2\n'), [("", "2")])

    def test_quoted_field_with_newline(self):
        table = parse_csv('a,b\n"one\ntwo",2\n3,4\n')
        self.assertEqual(table.rows, (("one\ntwo", "2"), ("3", "4")))

    def test_quoted_field_with_crlf_keeps_both_characters(self):
        self.assertEqual(rows('a\n"one\r\ntwo"\n'), [("one\r\ntwo",)])

    def test_quoted_field_with_bare_cr(self):
        self.assertEqual(rows('a\n"one\rtwo"\n'), [("one\rtwo",)])

    def test_quoted_field_at_end_of_file(self):
        self.assertEqual(rows('a\n"x"'), [("x",)])

    def test_quoted_header(self):
        self.assertEqual(parse_csv('"a,b",c\n1,2\n').header, ("a,b", "c"))

    def test_spaces_inside_quotes_are_kept(self):
        self.assertEqual(rows('a\n"  x  "\n'), [("  x  ",)])

    def test_quoted_field_then_crlf(self):
        self.assertEqual(rows('a\r\n"x"\r\n'), [("x",)])


class MalformedDocuments(unittest.TestCase):
    def test_quote_in_unquoted_field(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('a,b\n1,x"y\n')
        self.assertEqual(
            str(caught.exception), "line 2, column 4: quote in unquoted field."
        )

    def test_character_after_closing_quote(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('a,b\n1,"x"y\n')
        self.assertEqual(
            str(caught.exception),
            "line 2, column 6: unexpected character after closing quote.",
        )

    def test_character_after_closing_quote_at_header(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('"a"b,c\n1,2\n')
        self.assertEqual(
            str(caught.exception),
            "line 1, column 4: unexpected character after closing quote.",
        )

    def test_unterminated_quoted_field_points_at_the_opening_quote(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('a,b\n1,"x\n')
        self.assertEqual(
            str(caught.exception), "line 2, column 3: unterminated quoted field."
        )

    def test_unterminated_quoted_field_after_a_line_break(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('a\n"x\ny')
        self.assertEqual(
            str(caught.exception), "line 2, column 1: unterminated quoted field."
        )

    def test_column_counts_code_points(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('가,나\n1,x"y\n')
        self.assertEqual(
            str(caught.exception), "line 2, column 4: quote in unquoted field."
        )

    def test_line_after_a_quoted_line_break(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('a\n"x\ny"\n1"2\n')
        self.assertEqual(
            str(caught.exception), "line 4, column 2: quote in unquoted field."
        )


class HeaderRules(unittest.TestCase):
    def test_empty_column_name(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("a,,c\n1,2,3\n")
        self.assertEqual(
            str(caught.exception), "empty column name in header (column 2)."
        )

    def test_duplicate_column_name(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("id,name,id\n1,2,3\n")
        self.assertEqual(
            str(caught.exception),
            "duplicate column name 'id' (columns 1 and 3).",
        )

    def test_duplicate_quoted_column_name(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv('"a",a\n1,2\n')
        self.assertEqual(
            str(caught.exception), "duplicate column name 'a' (columns 1 and 2)."
        )


class RecordWidth(unittest.TestCase):
    def test_too_many_fields(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("a,b\n1,2,3\n")
        self.assertEqual(
            str(caught.exception),
            "line 2: this record has 3 fields, but the header has 2.",
        )

    def test_too_few_fields(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("a,b\n1\n")
        self.assertEqual(
            str(caught.exception),
            "line 2: this record has 1 field, but the header has 2.",
        )

    def test_line_of_the_offending_record(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("a\n1\n2\n3,4\n")
        self.assertEqual(
            str(caught.exception),
            "line 4: this record has 2 fields, but the header has 1.",
        )


class Delimiters(unittest.TestCase):
    def test_semicolon(self):
        self.assertEqual(rows("a;b\n1;2\n", ";"), [("1", "2")])

    def test_tab(self):
        self.assertEqual(rows("a\tb\n1\t2\n", "\t"), [("1", "2")])

    def test_pipe(self):
        self.assertEqual(rows("a|b\n1|2\n", "|"), [("1", "2")])

    def test_comma_is_not_a_delimiter_when_semicolon_is(self):
        self.assertEqual(rows("a;b\n1,5;2\n", ";"), [("1,5", "2")])

    def test_delimiter_inside_quotes(self):
        self.assertEqual(rows('a;b\n"1;5";2\n', ";"), [("1;5", "2")])

    def test_other_delimiter_inside_unquoted_field(self):
        self.assertEqual(rows("a\tb\n1,5\t2\n", "\t"), [("1,5", "2")])


class ByteOrderMark(unittest.TestCase):
    def test_leading_bom_is_dropped(self):
        table = parse_csv("\ufeffid,name\n1,Ada\n")
        self.assertEqual(table.header, ("id", "name"))

    def test_bom_alone_is_empty_input(self):
        with self.assertRaises(CsvError) as caught:
            parse_csv("\ufeff")
        self.assertEqual(str(caught.exception), "input is empty: no header row.")

    def test_bom_inside_the_document_is_content(self):
        table = parse_csv("a\n\ufeffx\n")
        self.assertEqual(table.rows, (("\ufeffx",),))


class TableValue(unittest.TestCase):
    def test_table_is_immutable(self):
        table = parse_csv("a\n1\n")
        self.assertIsInstance(table, Table)
        with self.assertRaises(AttributeError):
            table.header = ("b",)  # type: ignore[misc]

    def test_korean_content_survives(self):
        self.assertEqual(rows("이름,도시\n성호,대구\n"), [("성호", "대구")])


if __name__ == "__main__":
    unittest.main()
