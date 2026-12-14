"""Tests for textstats.report."""

import json
import unittest

from textstats.analysis import analyze
from textstats.report import json_string, render_json, render_text

SAMPLE = "one two two three three three"


def sample_analysis(top=3, ignore_case=False, source="sample.txt", text=SAMPLE):
    return analyze(source=source, text=text, top=top, ignore_case=ignore_case)


class RenderTextTests(unittest.TestCase):
    def test_metrics_are_labelled_and_aligned(self):
        report = render_text(sample_analysis())
        lines = report.splitlines()
        self.assertEqual(lines[0], "lines       1")
        self.assertEqual(lines[1], "words       6")
        self.assertEqual(lines[2], "characters  29")
        self.assertEqual(lines[3], "bytes       29")
        self.assertEqual(lines[4], "sentences   1")

    def test_header_names_the_case_mode(self):
        lines = render_text(sample_analysis()).splitlines()
        self.assertEqual(lines[5], "top 3 words of 3 distinct (case-sensitive):")

    def test_words_are_ranked_and_padded(self):
        lines = render_text(sample_analysis()).splitlines()
        self.assertEqual(lines[6], "  1. three                   3")
        self.assertEqual(lines[7], "  2. two                     2")
        self.assertEqual(lines[8], "  3. one                     1")

    def test_ignore_case_header(self):
        lines = render_text(sample_analysis(ignore_case=True)).splitlines()
        self.assertIn("(case-insensitive)", lines[5])

    def test_limit_shows_fewer_words_than_exist(self):
        report = render_text(sample_analysis(top=1))
        self.assertIn("top 1 words of 3 distinct", report)

    def test_long_word_widens_the_column(self):
        long_word = "antidisestablishmentarianism"
        report = render_text(sample_analysis(text=f"{long_word} {long_word} x"))
        lines = report.splitlines()
        self.assertTrue(lines[6].startswith(f"  1. {long_word}"))
        self.assertTrue(lines[7].startswith("  2. x"))
        self.assertEqual(len(lines[6]), len(lines[7]))
        self.assertTrue(lines[6].endswith(" 2"))
        self.assertTrue(lines[7].endswith(" 1"))

    def test_empty_input_has_no_word_rows(self):
        report = render_text(sample_analysis(text=""))
        lines = report.splitlines()
        self.assertEqual(lines[5], "top 0 words of 0 distinct (case-sensitive):")
        self.assertEqual(len(lines), 6)

    def test_every_report_ends_with_one_newline(self):
        report = render_text(sample_analysis())
        self.assertTrue(report.endswith("\n"))
        self.assertFalse(report.endswith("\n\n"))
        self.assertFalse(report.startswith("\n"))


class RenderJsonTests(unittest.TestCase):
    def test_json_is_valid_and_ordered(self):
        payload = json.loads(render_json(sample_analysis()))
        self.assertEqual(
            list(payload),
            [
                "input",
                "lines",
                "words",
                "characters",
                "bytes",
                "sentences",
                "distinctWords",
                "top",
                "ignoreCase",
                "wordFrequencies",
            ],
        )
        self.assertEqual(payload["input"], "sample.txt")
        self.assertEqual(payload["words"], 6)
        self.assertEqual(payload["distinctWords"], 3)
        self.assertFalse(payload["ignoreCase"])
        self.assertEqual(
            payload["wordFrequencies"],
            [
                {"word": "three", "count": 3},
                {"word": "two", "count": 2},
                {"word": "one", "count": 1},
            ],
        )

    def test_json_exact_layout(self):
        report = render_json(sample_analysis(top=1))
        self.assertEqual(
            report,
            "{\n"
            '  "input": "sample.txt",\n'
            '  "lines": 1,\n'
            '  "words": 6,\n'
            '  "characters": 29,\n'
            '  "bytes": 29,\n'
            '  "sentences": 1,\n'
            '  "distinctWords": 3,\n'
            '  "top": 1,\n'
            '  "ignoreCase": false,\n'
            '  "wordFrequencies": [\n'
            '    {"word": "three", "count": 3}\n'
            "  ]\n"
            "}\n",
        )

    def test_json_empty_word_list(self):
        payload = render_json(sample_analysis(text=""))
        self.assertIn('"wordFrequencies": []', payload)
        self.assertTrue(payload.endswith("}\n"))

    def test_ignore_case_flag_is_reported(self):
        payload = json.loads(render_json(sample_analysis(ignore_case=True)))
        self.assertTrue(payload["ignoreCase"])

    def test_stdio_name(self):
        payload = json.loads(render_json(sample_analysis(source="<stdin>")))
        self.assertEqual(payload["input"], "<stdin>")


class JsonStringTests(unittest.TestCase):
    def test_plain_text_is_quoted(self):
        self.assertEqual(json_string("word"), '"word"')

    def test_quotes_and_backslashes_are_escaped(self):
        self.assertEqual(json_string('a"b\\c'), '"a\\"b\\\\c"')

    def test_control_characters_are_escaped(self):
        self.assertEqual(json_string("a\nb\tc"), '"a\\nb\\tc"')
        self.assertEqual(json_string("\x01"), '"\\u0001"')

    def test_non_ascii_stays_readable(self):
        self.assertEqual(json_string("한글"), '"한글"')


if __name__ == "__main__":
    unittest.main()
