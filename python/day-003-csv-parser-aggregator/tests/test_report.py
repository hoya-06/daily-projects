"""The two reports, pinned to the character."""

from __future__ import annotations

import unittest

from csvagg.parser import Table, parse_csv
from csvagg.profile import profile_table
from csvagg.report import describe_delimiter, json_string, render_json, render_text


def profile(text: str, delimiter: str = ",", stats: bool = False, source: str = "<stdin>"):
    return profile_table(parse_csv(text, delimiter), source, delimiter, stats)


class TextReportTests(unittest.TestCase):
    def test_report_without_stats(self):
        report = render_text(profile("a,b\n1,x\n2,\n"))
        self.assertEqual(
            report,
            "input      <stdin>\n"
            "delimiter  ,\n"
            "rows       2\n"
            "columns    2\n"
            "\n"
            "column  type     count  empty  distinct\n"
            "a       integer      2      0         2\n"
            "b       text         1      1         1\n",
        )

    def test_report_with_stats(self):
        report = render_text(profile("a,b\n1,x\n2,\n", stats=True))
        self.assertEqual(
            report,
            "input      <stdin>\n"
            "delimiter  ,\n"
            "rows       2\n"
            "columns    2\n"
            "\n"
            "column  type     count  empty  distinct  min  max  sum  mean\n"
            "a       integer      2      0         2    1    2    3  1.50\n"
            "b       text         1      1         1    -    -    -     -\n",
        )

    def test_long_source_widens_the_summary_value(self):
        report = render_text(profile("a\n1\n", source="examples/sales-2026.csv"))
        self.assertIn("input      examples/sales-2026.csv\n", report)

    def test_a_long_column_name_widens_its_column(self):
        report = render_text(profile("averylongcolumnname\n1\n"))
        self.assertIn("averylongcolumnname  integer", report)
        self.assertIn("column".ljust(19) + "  type", report)

    def test_empty_column_shows_dashes_for_stats(self):
        report = render_text(profile("a\n\n", stats=True))
        self.assertIn("a       empty      0      1         0    -    -    -     -", report)

    def test_every_line_ends_without_trailing_space(self):
        report = render_text(profile("a,b\n1,x\n", stats=True))
        for line in report.splitlines():
            with self.subTest(line=line):
                self.assertEqual(line, line.rstrip())

    def test_tab_delimiter_is_shown_as_an_escape(self):
        report = render_text(profile("a\tb\n1\t2\n", "\t"))
        self.assertIn("delimiter  \\t\n", report)

    def test_space_delimiter_is_named(self):
        report = render_text(profile("a b\n1 2\n", " "))
        self.assertIn("delimiter  space\n", report)

    def test_korean_padding_counts_code_points(self):
        report = render_text(profile("이름,도시\n성호,대구\n민수,부산\n"))
        self.assertIn("이름".ljust(6) + "  text", report)
        self.assertIn("column" + "  " + "type", report)

    def test_report_ends_with_one_newline(self):
        report = render_text(profile("a\n1\n"))
        self.assertTrue(report.endswith("\n"))
        self.assertFalse(report.endswith("\n\n"))


class DelimiterLabelTests(unittest.TestCase):
    def test_tab(self):
        self.assertEqual(describe_delimiter("\t"), "\\t")

    def test_space(self):
        self.assertEqual(describe_delimiter(" "), "space")

    def test_comma(self):
        self.assertEqual(describe_delimiter(","), ",")

    def test_semicolon(self):
        self.assertEqual(describe_delimiter(";"), ";")


class JsonReportTests(unittest.TestCase):
    def test_report(self):
        report = render_json(profile("a,b\n1,x\n", stats=True))
        self.assertEqual(
            report,
            "{\n"
            '  "input": "<stdin>",\n'
            '  "delimiter": ",",\n'
            '  "rows": 1,\n'
            '  "columns": 2,\n'
            '  "stats": true,\n'
            '  "columnProfiles": [\n'
            '    {"name": "a", "type": "integer", "count": 1, "empty": 0, '
            '"distinct": 1, "min": 1, "max": 1, "sum": 1, "mean": 1.00},\n'
            '    {"name": "b", "type": "text", "count": 1, "empty": 0, "distinct": 1}\n'
            "  ]\n"
            "}\n",
        )

    def test_without_stats_there_are_no_aggregate_keys(self):
        report = render_json(profile("a\n1\n"))
        self.assertIn('"stats": false', report)
        self.assertNotIn('"min"', report)

    def test_decimal_aggregates_are_numbers(self):
        report = render_json(profile("n\n1.5\n2\n", stats=True))
        self.assertIn('"sum": 3.5, "mean": 1.75', report)

    def test_tab_delimiter_is_escaped(self):
        report = render_json(profile("a\tb\n1\t2\n", "\t"))
        self.assertIn('"delimiter": "\\t"', report)

    def test_korean_is_left_readable(self):
        report = render_json(profile("이름\n성호\n"))
        self.assertIn('"name": "이름"', report)

    def test_quote_and_backslash_are_escaped(self):
        report = render_json(profile('"a""b",c\\d\n1,2\n'))
        self.assertIn('"name": "a\\"b"', report)
        self.assertIn('"name": "c\\\\d"', report)

    def test_control_characters_are_escaped(self):
        table = Table(header=("a\nb", "c\td", "e\x01f"), rows=(("1", "2", "3"),))
        report = render_json(profile_table(table, "x.csv", ",", False))
        self.assertIn('"name": "a\\nb"', report)
        self.assertIn('"name": "c\\td"', report)
        self.assertIn('"name": "e\\u0001f"', report)

    def test_report_ends_with_one_newline(self):
        report = render_json(profile("a\n1\n"))
        self.assertTrue(report.endswith("}\n"))


class JsonStringTests(unittest.TestCase):
    def test_plain(self):
        self.assertEqual(json_string("abc"), '"abc"')

    def test_quote(self):
        self.assertEqual(json_string('a"b'), '"a\\"b"')

    def test_backslash(self):
        self.assertEqual(json_string("a\\b"), '"a\\\\b"')

    def test_newline_and_carriage_return(self):
        self.assertEqual(json_string("a\nb\rc"), '"a\\nb\\rc"')

    def test_backspace_and_form_feed(self):
        self.assertEqual(json_string("a\bb\fc"), '"a\\bb\\fc"')

    def test_control_character(self):
        self.assertEqual(json_string("\x02"), '"\\u0002"')

    def test_korean(self):
        self.assertEqual(json_string("성호"), '"성호"')

    def test_empty(self):
        self.assertEqual(json_string(""), '""')


if __name__ == "__main__":
    unittest.main()
