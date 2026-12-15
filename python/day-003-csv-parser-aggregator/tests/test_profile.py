"""Column inference and the aggregates that follow from it."""

from __future__ import annotations

import unittest

from csvagg.errors import CsvError
from csvagg.parser import parse_csv
from csvagg.profile import (
    KIND_DECIMAL,
    KIND_EMPTY,
    KIND_INTEGER,
    KIND_TEXT,
    profile_table,
)


def profile(text: str, delimiter: str = ",", stats: bool = True):
    return profile_table(parse_csv(text, delimiter), "<stdin>", delimiter, stats)


class InferenceTests(unittest.TestCase):
    def test_integers(self):
        column = profile("n\n1\n-2\n+3\n").columns[0]
        self.assertEqual(column.kind, KIND_INTEGER)

    def test_mixed_integer_and_decimal_is_a_decimal_column(self):
        column = profile("n\n1\n2.5\n").columns[0]
        self.assertEqual(column.kind, KIND_DECIMAL)

    def test_decimal_column_keeps_integer_values(self):
        column = profile("n\n2.5\n3\n").columns[0]
        self.assertEqual(column.render_total(), "5.5")

    def test_one_unreadable_value_makes_the_column_text(self):
        column = profile("n\n1\nn/a\n2\n").columns[0]
        self.assertEqual(column.kind, KIND_TEXT)

    def test_an_exponent_makes_the_column_text(self):
        column = profile("n\n1e3\n").columns[0]
        self.assertEqual(column.kind, KIND_TEXT)

    def test_words_are_text(self):
        self.assertEqual(profile("n\nalpha\n").columns[0].kind, KIND_TEXT)

    def test_no_values_is_an_empty_column(self):
        column = profile("n\n\n").columns[0]
        self.assertEqual(column.kind, KIND_EMPTY)

    def test_all_empty_in_a_wider_table(self):
        column = profile("a,b\n1,\n2,\n").columns[1]
        self.assertEqual(column.kind, KIND_EMPTY)
        self.assertEqual(column.count, 0)
        self.assertEqual(column.empty, 2)

    def test_named_numbers_are_text(self):
        column = profile("n\n1_000\n").columns[0]
        self.assertEqual(column.kind, KIND_TEXT)


class CountingTests(unittest.TestCase):
    def test_counts_and_empties(self):
        column = profile("n\n1\n\n3\n").columns[0]
        self.assertEqual(column.count, 2)
        self.assertEqual(column.empty, 1)

    def test_distinct_integers(self):
        self.assertEqual(profile("n\n1\n2\n2\n").columns[0].distinct, 2)

    def test_distinct_compares_values_not_spellings(self):
        self.assertEqual(profile("n\n1\n01\n+1\n").columns[0].distinct, 1)

    def test_distinct_decimals(self):
        self.assertEqual(profile("n\n1.0\n1\n1.00\n").columns[0].distinct, 1)

    def test_distinct_text_is_exact(self):
        column = profile("n\nSeoul\nseoul\nSeoul \n").columns[0]
        self.assertEqual(column.distinct, 3)

    def test_empty_values_are_not_distinct(self):
        self.assertEqual(profile("n\n\n\n").columns[0].distinct, 0)

    def test_every_cell_counts_once(self):
        table = profile("a,b\n1,x\n2,y\n3,\n")
        self.assertEqual(table.rows, 3)
        self.assertEqual(table.columns[0].count, 3)
        self.assertEqual(table.columns[1].count, 2)
        self.assertEqual(table.columns[1].empty, 1)


class AggregateTests(unittest.TestCase):
    def test_minimum_and_maximum(self):
        column = profile("n\n3\n1\n2\n").columns[0]
        self.assertEqual(column.render_minimum(), "1")
        self.assertEqual(column.render_maximum(), "3")

    def test_sum(self):
        self.assertEqual(profile("n\n3\n1\n2\n").columns[0].render_total(), "6")

    def test_mean_is_two_places(self):
        self.assertEqual(profile("n\n1\n2\n").columns[0].render_mean(), "1.50")

    def test_mean_rounds_half_away_from_zero(self):
        self.assertEqual(profile("n\n1\n1\n1\n1\n1\n1\n1\n2\n").columns[0].render_mean(), "1.13")

    def test_negative_mean(self):
        self.assertEqual(profile("n\n-1\n-2\n").columns[0].render_mean(), "-1.50")

    def test_decimal_arithmetic_is_exact(self):
        column = profile("n\n0.1\n0.2\n").columns[0]
        self.assertEqual(column.render_total(), "0.3")

    def test_decimal_minimum_keeps_six_places(self):
        column = profile("n\n0.000001\n0.5\n").columns[0]
        self.assertEqual(column.render_minimum(), "0.000001")

    def test_text_column_has_no_aggregates(self):
        column = profile("n\nalpha\nbeta\n").columns[0]
        self.assertIsNone(column.minimum)
        self.assertFalse(column.is_numeric)
        with self.assertRaises(ValueError):
            column.render_minimum()

    def test_aggregates_exist_without_the_flag(self):
        column = profile("n\n1\n2\n", stats=False).columns[0]
        self.assertEqual(column.render_total(), "3")

    def test_sum_overflow_is_reported_with_the_column_name(self):
        rows = "".join("1000000000000.0\n" for _ in range(10))
        with self.assertRaises(CsvError) as caught:
            profile("amount\n" + rows)
        self.assertEqual(
            str(caught.exception),
            "column 'amount': the sum does not fit in a 64-bit integer.",
        )

    def test_sum_within_range_is_accepted(self):
        rows = "".join("1000000000000.0\n" for _ in range(9))
        column = profile("amount\n" + rows).columns[0]
        self.assertEqual(column.render_total(), "9000000000000")


class DocumentLevelTests(unittest.TestCase):
    def test_rows_and_columns_are_carried(self):
        table = profile("a,b\n1,2\n3,4\n")
        self.assertEqual(table.rows, 2)
        self.assertEqual(len(table.columns), 2)

    def test_source_and_delimiter_are_carried(self):
        table = profile_table(parse_csv("a;b\n1;2\n", ";"), "x.csv", ";", True)
        self.assertEqual(table.source, "x.csv")
        self.assertEqual(table.delimiter, ";")

    def test_include_stats_is_carried(self):
        self.assertTrue(profile("a\n1\n", stats=True).include_stats)
        self.assertFalse(profile("a\n1\n", stats=False).include_stats)

    def test_column_order_follows_the_header(self):
        table = profile("z,a,m\n1,2,3\n")
        self.assertEqual([column.name for column in table.columns], ["z", "a", "m"])

    def test_header_only_document_has_empty_columns(self):
        table = profile("a,b\n")
        self.assertEqual(table.rows, 0)
        self.assertEqual([column.kind for column in table.columns], [KIND_EMPTY, KIND_EMPTY])

    def test_korean_text_column(self):
        table = profile("이름\n성호\n민수\n성호\n")
        self.assertEqual(table.columns[0].kind, KIND_TEXT)
        self.assertEqual(table.columns[0].distinct, 2)


if __name__ == "__main__":
    unittest.main()
