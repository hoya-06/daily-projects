"""Tests for textstats.counters."""

import unittest

from textstats import counters


class CharacterClassTests(unittest.TestCase):
    def test_letters_digits_and_underscore_are_word_characters(self):
        for ch in ("a", "Z", "0", "9", "_", "한", "é"):
            self.assertTrue(counters.is_word_char(ch), ch)

    def test_punctuation_and_space_are_not_word_characters(self):
        for ch in (" ", ",", ".", "-", "'", "’", "!", "🙂"):
            self.assertFalse(counters.is_word_char(ch), ch)

    def test_terminators(self):
        self.assertTrue(counters.is_terminator("."))
        self.assertTrue(counters.is_terminator("!"))
        self.assertTrue(counters.is_terminator("?"))
        self.assertFalse(counters.is_terminator(","))

    def test_only_ascii_whitespace_counts_as_space(self):
        for ch in (" ", "\t", "\n", "\r", "\v", "\f"):
            self.assertTrue(counters.is_space(ch), repr(ch))
        self.assertFalse(counters.is_space("\u00a0"))  # no-break space


class TokenizeTests(unittest.TestCase):
    def test_simple_sentence(self):
        self.assertEqual(counters.tokenize("Hello world"), ["Hello", "world"])

    def test_punctuation_is_dropped(self):
        self.assertEqual(
            counters.tokenize("Hi, there! (yes) [ok]; done."),
            ["Hi", "there", "yes", "ok", "done"],
        )

    def test_apostrophe_inside_a_word_is_kept(self):
        self.assertEqual(counters.tokenize("don't stop"), ["don't", "stop"])
        self.assertEqual(counters.tokenize("it’s fine"), ["it’s", "fine"])

    def test_surrounding_quotes_are_dropped(self):
        self.assertEqual(counters.tokenize("'quoted' and \"double\""), ["quoted", "and", "double"])

    def test_empty_apostrophes_do_not_start_a_word(self):
        self.assertEqual(counters.tokenize("rock''n"), ["rock", "n"])

    def test_digits_and_underscores_belong_to_words(self):
        self.assertEqual(counters.tokenize("v2 _private snake_case 3.14"), ["v2", "_private", "snake_case", "3", "14"])

    def test_unicode_words(self):
        self.assertEqual(counters.tokenize("안녕하세요 세계"), ["안녕하세요", "세계"])
        self.assertEqual(counters.tokenize("café naïve"), ["café", "naïve"])

    def test_emoji_separate_words(self):
        self.assertEqual(counters.tokenize("good🙂day"), ["good", "day"])

    def test_empty_and_punctuation_only(self):
        self.assertEqual(counters.tokenize(""), [])
        self.assertEqual(counters.tokenize(" ... --- "), [])

    def test_trailing_apostrophe_is_dropped(self):
        self.assertEqual(counters.tokenize("words'"), ["words"])


class LineCountingTests(unittest.TestCase):
    def test_empty_text_has_no_lines(self):
        self.assertEqual(counters.count_lines(""), 0)

    def test_text_without_final_newline(self):
        self.assertEqual(counters.count_lines("a\nb"), 2)

    def test_text_with_final_newline(self):
        self.assertEqual(counters.count_lines("a\nb\n"), 2)

    def test_single_newline_is_one_line(self):
        self.assertEqual(counters.count_lines("\n"), 1)

    def test_blank_lines_count(self):
        self.assertEqual(counters.count_lines("a\n\nb\n"), 3)

    def test_carriage_return_only_text_is_one_line(self):
        self.assertEqual(counters.count_lines("a\rb"), 1)


class SentenceCountingTests(unittest.TestCase):
    def test_empty_text(self):
        self.assertEqual(counters.count_sentences(""), 0)

    def test_text_without_terminator_is_one_sentence(self):
        self.assertEqual(counters.count_sentences("just words"), 1)

    def test_two_sentences(self):
        self.assertEqual(counters.count_sentences("Hello. Bye!"), 2)

    def test_leading_ellipsis_is_not_a_sentence(self):
        self.assertEqual(counters.count_sentences("... and then"), 1)

    def test_terminator_run_counts_once(self):
        self.assertEqual(counters.count_sentences("Really?! Yes."), 2)

    def test_decimal_point_does_not_split(self):
        self.assertEqual(counters.count_sentences("Pi is 3.14159 and that is it."), 1)

    def test_no_space_after_full_stop_does_not_split(self):
        self.assertEqual(counters.count_sentences("A.B"), 1)

    def test_terminator_run_at_end(self):
        self.assertEqual(counters.count_sentences("Wait..."), 1)

    def test_newline_does_not_end_a_sentence(self):
        # Prose is often hard-wrapped, so only . ! ? end a sentence.
        self.assertEqual(counters.count_sentences("One\nTwo\n"), 1)
        self.assertEqual(counters.count_sentences("One.\nTwo.\n"), 2)

    def test_korean_sentences(self):
        self.assertEqual(counters.count_sentences("안녕하세요. 반갑습니다!"), 2)

    def test_punctuation_only_is_no_sentence(self):
        self.assertEqual(counters.count_sentences("?!."), 0)


class MeasureTests(unittest.TestCase):
    def test_ascii_text(self):
        metrics = counters.measure("One two.\nThree\n")
        self.assertEqual(metrics.lines, 2)
        self.assertEqual(metrics.words, 3)
        self.assertEqual(metrics.characters, 15)
        self.assertEqual(metrics.bytes, 15)
        self.assertEqual(metrics.sentences, 2)

    def test_multibyte_text_counts_characters_and_bytes_differently(self):
        metrics = counters.measure("한글\n")
        self.assertEqual(metrics.characters, 3)
        self.assertEqual(metrics.bytes, 7)

    def test_astral_character_is_one_character(self):
        metrics = counters.measure("𝄞")
        self.assertEqual(metrics.characters, 1)
        self.assertEqual(metrics.bytes, 4)

    def test_tokens_can_be_reused(self):
        text = "One two three"
        tokens = counters.tokenize(text)
        self.assertEqual(counters.measure(text, tokens).words, len(tokens))

    def test_empty_text(self):
        metrics = counters.measure("")
        self.assertEqual(
            (metrics.lines, metrics.words, metrics.characters, metrics.bytes, metrics.sentences),
            (0, 0, 0, 0, 0),
        )


if __name__ == "__main__":
    unittest.main()
