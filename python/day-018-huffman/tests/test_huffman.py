"""Tests for the Huffman coder: frequency table, heap, tree, codes, encode/decode."""

from __future__ import annotations

import heapq
import random
import unittest

from huffops.errors import HuffmanError
from huffops.huffman import (
    MAX_FREQUENCY,
    Huffman,
    display_char,
    format_code_point,
)


def make(freqs, text=None):
    """Creates a coder from ``[(symbol_or_char, count), ...]`` or from text."""
    coder = Huffman()
    if text is not None:
        coder.set_text(text)
    else:
        for symbol, count in freqs:
            if isinstance(symbol, str):
                symbol = ord(symbol)
            coder.set_freq(symbol, count)
    return coder


def weighted_path_length(codes):
    """Sum of frequency * code length over ``(symbol, freq, bits)`` entries."""
    return sum(freq * len(bits) for _, freq, bits in codes)


def reference_wpl(freqs):
    """Independent heapq-based Huffman reference: optimal weighted path length."""
    if not freqs:
        return 0
    if len(freqs) == 1:
        return freqs[0]
    heap = list(freqs)
    heapq.heapify(heap)
    total = 0
    while len(heap) > 1:
        first = heapq.heappop(heap)
        second = heapq.heappop(heap)
        merged = first + second
        total += merged
        heapq.heappush(heap, merged)
    return total


class DisplayTests(unittest.TestCase):
    def test_format_code_point(self) -> None:
        self.assertEqual(format_code_point(0x61), "U+0061")
        self.assertEqual(format_code_point(0xAC00), "U+AC00")
        self.assertEqual(format_code_point(0x1F44B), "U+1F44B")

    def test_display_char(self) -> None:
        self.assertEqual(display_char(0x61), "a")
        self.assertEqual(display_char(0xAC00), "가")
        self.assertEqual(display_char(0x1F44B), "👋")
        self.assertEqual(display_char(0xE000), "\ue000")
        self.assertEqual(display_char(0x00), "\\u0000")
        self.assertEqual(display_char(0x0A), "\\u000A")
        self.assertEqual(display_char(0x7F), "\\u007F")
        self.assertEqual(display_char(0x20), " ")


class FrequencyTableTests(unittest.TestCase):
    def test_initially_empty(self) -> None:
        coder = Huffman()
        self.assertEqual(coder.symbol_count, 0)
        self.assertEqual(coder.tree_nodes, 0)
        self.assertFalse(coder.built)
        self.assertEqual(coder.dump_lines(), ["symbols: 0", "built: no"])

    def test_freq_insert_keeps_code_point_order(self) -> None:
        coder = make([("r", 2), ("a", 5), ("👋", 1), ("가", 3), ("b", 2)])
        self.assertEqual(
            coder.dump_lines(),
            [
                "symbols: 5",
                "built: no",
                "a (U+0061): 5",
                "b (U+0062): 2",
                "r (U+0072): 2",
                "가 (U+AC00): 3",
                "👋 (U+1F44B): 1",
            ],
        )
        self.assertEqual(coder.symbol_count, 5)

    def test_freq_overwrite(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        coder.set_freq(ord("a"), 7)
        self.assertEqual(coder.dump_lines()[2:], ["a (U+0061): 7", "b (U+0062): 2"])

    def test_freq_zero_removes_and_missing_zero_is_noop(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        coder.set_freq(ord("a"), 0)
        coder.set_freq(ord("z"), 0)
        self.assertEqual(coder.dump_lines(), ["symbols: 1", "built: no", "b (U+0062): 2"])

    def test_freq_with_embedded_nul(self) -> None:
        coder = make([(0x0000, 4), ("a", 1)])
        self.assertEqual(
            coder.dump_lines()[2:],
            ["\\u0000 (U+0000): 4", "a (U+0061): 1"],
        )

    def test_text_counts(self) -> None:
        coder = make(None, text="abracadabra")
        self.assertEqual(
            coder.dump_lines(),
            [
                "symbols: 5",
                "built: no",
                "a (U+0061): 5",
                "b (U+0062): 2",
                "c (U+0063): 1",
                "d (U+0064): 1",
                "r (U+0072): 2",
            ],
        )
        self.assertEqual(coder.text, [ord(c) for c in "abracadabra"])

    def test_text_unicode_symbols(self) -> None:
        coder = make(None, text="가나가👋\ue000가")
        self.assertEqual(
            coder.dump_lines(),
            [
                "symbols: 4",
                "built: no",
                "가 (U+AC00): 3",
                "나 (U+B098): 1",
                "\ue000 (U+E000): 1",
                "👋 (U+1F44B): 1",
            ],
        )

    def test_text_with_nul_code_point(self) -> None:
        coder = make(None, text="a\x00a")
        self.assertEqual(coder.symbol_count, 2)
        self.assertEqual(coder.dump_lines()[2:], ["\\u0000 (U+0000): 1", "a (U+0061): 2"])

    def test_text_empty_and_clear_text(self) -> None:
        coder = make(None, text="abc")
        coder.build()
        self.assertTrue(coder.built)
        coder.set_text(None)
        self.assertEqual(coder.symbol_count, 0)
        self.assertFalse(coder.built)
        coder.set_text("xyz")
        coder.build()
        coder.clear_text()
        self.assertEqual(coder.symbol_count, 0)
        self.assertEqual(coder.text, [])
        self.assertFalse(coder.built)

    def test_text_replaces_explicit_frequencies(self) -> None:
        coder = make([("z", 9), ("a", 2)])
        coder.set_text("aa")
        self.assertEqual(coder.dump_lines()[2:], ["a (U+0061): 2"])

    def test_freq_updates_text_derived_table(self) -> None:
        coder = make(None, text="aaab")
        coder.set_freq(ord("b"), 5)
        coder.set_freq(ord("c"), 3)
        self.assertEqual(
            coder.dump_lines()[2:],
            ["a (U+0061): 3", "b (U+0062): 5", "c (U+0063): 3"],
        )

    def test_freq_invalidates_built_tree(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        coder.build()
        self.assertTrue(coder.built)
        self.assertEqual(coder.tree_nodes, 3)
        coder.set_freq(ord("a"), 3)
        self.assertFalse(coder.built)
        self.assertEqual(coder.tree_nodes, 0)

    def test_text_invalidates_built_tree(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        coder.build()
        coder.set_text("abc")
        self.assertFalse(coder.built)
        self.assertEqual(coder.tree_nodes, 0)


class BuildTests(unittest.TestCase):
    def test_build_empty_table_is_error(self) -> None:
        coder = Huffman()
        with self.assertRaises(HuffmanError) as caught:
            coder.build()
        self.assertEqual(str(caught.exception), "cannot build a Huffman tree with no symbols.")
        self.assertEqual(coder.builds, 0)
        self.assertFalse(coder.built)

    def test_single_symbol(self) -> None:
        coder = make([("x", 7)])
        coder.build()
        self.assertTrue(coder.built)
        self.assertEqual(coder.tree_nodes, 1)
        self.assertEqual(coder.codes_lines(), ["x (U+0078, freq=7): 0"])
        self.assertEqual(coder.tree_lines(), ["freq=7 x (U+0078)"])
        self.assertEqual(coder.builds, 1)
        self.assertEqual(coder.heap_pushes, 1)
        self.assertEqual(coder.heap_pops, 0)
        self.assertEqual(coder.comparisons, 0)
        self.assertEqual(coder.merges, 0)

    def test_two_symbols_equal_weights(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        self.assertEqual(coder.codes_lines(), ["a (U+0061, freq=1): 0", "b (U+0062, freq=1): 1"])
        self.assertEqual(
            coder.tree_lines(),
            ["freq=2 internal", "  freq=1 a (U+0061)", "  freq=1 b (U+0062)"],
        )
        self.assertEqual(coder.heap_pushes, 3)
        self.assertEqual(coder.heap_pops, 2)
        self.assertEqual(coder.comparisons, 1)
        self.assertEqual(coder.merges, 1)
        self.assertEqual(coder.tree_nodes, 3)

    def test_four_equal_weights_tie_break(self) -> None:
        coder = make([("a", 1), ("b", 1), ("c", 1), ("d", 1)])
        coder.build()
        self.assertEqual(
            coder.codes_lines(),
            [
                "a (U+0061, freq=1): 00",
                "b (U+0062, freq=1): 01",
                "c (U+0063, freq=1): 10",
                "d (U+0064, freq=1): 11",
            ],
        )
        self.assertEqual(
            coder.tree_lines(),
            [
                "freq=4 internal",
                "  freq=2 internal",
                "    freq=1 a (U+0061)",
                "    freq=1 b (U+0062)",
                "  freq=2 internal",
                "    freq=1 c (U+0063)",
                "    freq=1 d (U+0064)",
            ],
        )
        self.assertEqual(coder.heap_pushes, 7)
        self.assertEqual(coder.heap_pops, 6)
        self.assertEqual(coder.merges, 3)
        self.assertEqual(coder.tree_nodes, 7)

    def test_abracadabra_codes_and_tree(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        self.assertEqual(
            coder.codes_lines(),
            [
                "a (U+0061, freq=5): 0",
                "b (U+0062, freq=2): 110",
                "c (U+0063, freq=1): 100",
                "d (U+0064, freq=1): 101",
                "r (U+0072, freq=2): 111",
            ],
        )
        self.assertEqual(
            coder.tree_lines(),
            [
                "freq=11 internal",
                "  freq=5 a (U+0061)",
                "  freq=6 internal",
                "    freq=2 internal",
                "      freq=1 c (U+0063)",
                "      freq=1 d (U+0064)",
                "    freq=4 internal",
                "      freq=2 b (U+0062)",
                "      freq=2 r (U+0072)",
            ],
        )
        self.assertEqual(coder.builds, 1)
        self.assertEqual(coder.heap_pushes, 9)
        self.assertEqual(coder.heap_pops, 8)
        self.assertEqual(coder.merges, 4)
        self.assertEqual(coder.heap_pushes, 2 * 5 - 1)
        self.assertEqual(coder.heap_pops, 2 * (5 - 1))

    def test_rebuild_counts_again_and_is_deterministic(self) -> None:
        coder = make([("a", 3), ("b", 1), ("c", 2)])
        coder.build()
        first_codes = coder.codes_lines()
        first_tree = coder.tree_lines()
        coder.build()
        self.assertEqual(coder.codes_lines(), first_codes)
        self.assertEqual(coder.tree_lines(), first_tree)
        self.assertEqual(coder.builds, 2)
        self.assertEqual(coder.merges, 4)
        self.assertEqual(coder.heap_pushes, 10)
        self.assertEqual(coder.heap_pops, 8)

    def test_frequency_overflow(self) -> None:
        coder = make([("a", MAX_FREQUENCY), ("b", 1)])
        with self.assertRaises(HuffmanError) as caught:
            coder.build()
        self.assertEqual(str(caught.exception), "frequency overflow.")
        self.assertFalse(coder.built)
        self.assertEqual(coder.builds, 0)
        self.assertEqual(coder.heap_pushes, 0)
        self.assertEqual(coder.merges, 0)

    def test_frequency_overflow_exact_boundary_is_ok(self) -> None:
        coder = make([("a", MAX_FREQUENCY - 1), ("b", 1)])
        coder.build()
        self.assertTrue(coder.built)
        self.assertEqual(coder.tree_lines()[0], f"freq={MAX_FREQUENCY} internal")

    def test_frequency_overflow_at_second_merge(self) -> None:
        coder = make(
            [("a", MAX_FREQUENCY // 2 + 1), ("b", MAX_FREQUENCY // 2 + 1), ("c", 1)]
        )
        with self.assertRaises(HuffmanError) as caught:
            coder.build()
        self.assertEqual(str(caught.exception), "frequency overflow.")
        self.assertFalse(coder.built)

    def test_zero_frequencies_never_entered(self) -> None:
        coder = make([("a", 1)])
        coder.set_freq(ord("b"), 0)
        coder.build()
        self.assertEqual(coder.symbol_count, 1)

    def test_queries_without_tree_are_errors(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        for call in (coder.codes_lines, coder.tree_lines, lambda: coder.encode("a"), lambda: coder.decode("0")):
            with self.assertRaises(HuffmanError) as caught:
                call()
            self.assertEqual(str(caught.exception), "no Huffman tree has been built.")

    def test_queries_after_invalidation_are_errors(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        coder.build()
        coder.set_freq(ord("a"), 4)
        with self.assertRaises(HuffmanError) as caught:
            coder.codes_lines()
        self.assertEqual(str(caught.exception), "no Huffman tree has been built.")


class EncodeDecodeTests(unittest.TestCase):
    def test_encode_current_text(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        bits = coder.encode(None)
        self.assertEqual(bits, "01101110100010101101110")
        self.assertEqual(coder.encodes, 1)
        self.assertEqual(coder.encoded_bits, 23)
        self.assertEqual(coder.last_code_length, 23)

    def test_encode_explicit_token(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        self.assertEqual(coder.encode("cab"), "1000110")
        self.assertEqual(coder.encoded_bits, 7)
        self.assertEqual(coder.last_code_length, 7)

    def test_encode_without_argument_and_empty_text(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        # The current text was never set, so it is empty.
        self.assertEqual(coder.encode(None), "")
        self.assertEqual(coder.encodes, 1)
        self.assertEqual(coder.encoded_bits, 0)
        self.assertEqual(coder.last_code_length, 0)

    def test_encode_empty_text_with_token(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        coder.build()
        self.assertEqual(coder.encode(""), "")
        self.assertEqual(coder.encodes, 1)
        self.assertEqual(coder.last_code_length, 0)

    def test_encode_unknown_symbol(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        with self.assertRaises(HuffmanError) as caught:
            coder.encode("az")
        self.assertEqual(
            str(caught.exception), "symbol z (U+007A) is not in the frequency table."
        )
        self.assertEqual(coder.encodes, 0)
        self.assertEqual(coder.encoded_bits, 0)
        self.assertIsNone(coder.last_code_length)

    def test_encode_unknown_unicode_symbol_message(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        with self.assertRaises(HuffmanError) as caught:
            coder.encode("👋")
        self.assertEqual(
            str(caught.exception), "symbol 👋 (U+1F44B) is not in the frequency table."
        )

    def test_decode_round_trip(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        bits = coder.encode(None)
        self.assertEqual(coder.decode(bits), "abracadabra")
        self.assertEqual(coder.decodes, 1)
        self.assertEqual(coder.decoded_chars, 11)

    def test_decode_empty(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        self.assertEqual(coder.decode(None), "")
        self.assertEqual(coder.decode(""), "")
        self.assertEqual(coder.decodes, 2)
        self.assertEqual(coder.decoded_chars, 0)

    def test_decode_incomplete(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        with self.assertRaises(HuffmanError) as caught:
            coder.decode("11")
        self.assertEqual(
            str(caught.exception), "invalid bitstring: incomplete code at end."
        )
        self.assertEqual(coder.decodes, 0)
        self.assertEqual(coder.decoded_chars, 0)

    def test_decode_unexpected_character(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        for bad in ("2", "0x", "0 1", "안", "👋"):
            with self.assertRaises(HuffmanError) as caught:
                coder.decode(bad)
            self.assertTrue(
                str(caught.exception).startswith("invalid bitstring: unexpected character '"),
                str(caught.exception),
            )
        self.assertEqual(coder.decodes, 0)

    def test_decode_unexpected_control_character_escape(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        with self.assertRaises(HuffmanError) as caught:
            coder.decode("0\x7F")
        self.assertEqual(
            str(caught.exception),
            "invalid bitstring: unexpected character '\\u007F'.",
        )

    def test_decode_single_symbol_tree(self) -> None:
        coder = make([("x", 5)])
        coder.build()
        self.assertEqual(coder.decode("000"), "xxx")
        self.assertEqual(coder.decode(""), "")
        with self.assertRaises(HuffmanError) as caught:
            coder.decode("1")
        self.assertEqual(
            str(caught.exception), "invalid bitstring: bit '1' does not match any code."
        )
        with self.assertRaises(HuffmanError) as caught:
            coder.decode("0001")
        self.assertEqual(
            str(caught.exception), "invalid bitstring: bit '1' does not match any code."
        )
        with self.assertRaises(HuffmanError) as caught:
            coder.decode("02")
        self.assertEqual(
            str(caught.exception), "invalid bitstring: unexpected character '2'."
        )

    def test_decode_two_symbol_tree_any_complete_bitstring(self) -> None:
        coder = make([("a", 1), ("b", 1)])
        coder.build()
        self.assertEqual(coder.decode("0101"), "abab")
        self.assertEqual(coder.decoded_chars, 4)

    def test_encode_decode_unicode_and_nul(self) -> None:
        coder = make(None, text="가나가👋\ue000가")
        coder.build()
        bits = coder.encode(None)
        self.assertEqual(coder.decode(bits), "가나가👋\ue000가")

    def test_encode_decode_embedded_nul(self) -> None:
        coder = make(None, text="a\x00b\x00a")
        coder.build()
        bits = coder.encode(None)
        self.assertEqual(coder.decode(bits), "a\x00b\x00a")
        self.assertEqual(coder.decoded_chars, 5)

    def test_failed_decode_leaves_counters(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        with self.assertRaises(HuffmanError):
            coder.decode("2")
        self.assertEqual(coder.decodes, 0)
        self.assertEqual(coder.decoded_chars, 0)


class ClearTests(unittest.TestCase):
    def test_clear_resets_current_state_keeps_counters(self) -> None:
        coder = make(None, text="abracadabra")
        coder.build()
        coder.encode(None)
        coder.decode("0")
        coder.clear()
        self.assertEqual(coder.text, [])
        self.assertEqual(coder.symbol_count, 0)
        self.assertEqual(coder.tree_nodes, 0)
        self.assertFalse(coder.built)
        self.assertIsNone(coder.last_code_length)
        self.assertEqual(coder.dump_lines(), ["symbols: 0", "built: no"])
        self.assertEqual(coder.builds, 1)
        self.assertEqual(coder.encodes, 1)
        self.assertEqual(coder.decodes, 1)
        self.assertEqual(coder.encoded_bits, 23)
        self.assertEqual(coder.decoded_chars, 1)
        self.assertEqual(coder.heap_pushes, 9)
        self.assertEqual(coder.merges, 4)

    def test_clear_then_reuse(self) -> None:
        coder = make(None, text="ab")
        coder.build()
        coder.clear()
        coder.set_text("xy")
        coder.build()
        self.assertEqual(coder.builds, 2)
        self.assertEqual(coder.codes_lines(), ["x (U+0078, freq=1): 0", "y (U+0079, freq=1): 1"])

    def test_encode_does_not_reset_on_rebuild(self) -> None:
        coder = make([("a", 1), ("b", 2)])
        coder.build()
        coder.encode("a")
        self.assertEqual(coder.last_code_length, 1)
        coder.set_freq(ord("a"), 3)
        self.assertEqual(coder.last_code_length, 1)
        coder.build()
        self.assertEqual(coder.last_code_length, 1)


class PropertiesTests(unittest.TestCase):
    def assert_prefix_free(self, codes) -> None:
        bitstrings = [bits for _, _, bits in codes]
        for i, left in enumerate(bitstrings):
            for j, right in enumerate(bitstrings):
                if i != j:
                    self.assertFalse(
                        right.startswith(left),
                        f"code {left!r} is a prefix of {right!r}",
                    )

    def test_prefix_free_and_optimal_on_known_distributions(self) -> None:
        distributions = [
            [("a", 1), ("b", 1)],
            [("a", 1), ("b", 1), ("c", 1)],
            [("a", 5), ("b", 2), ("c", 1), ("d", 1), ("r", 2)],
            [("a", 1), ("b", 2), ("c", 3), ("d", 4), ("e", 5)],
            [("a", 10), ("b", 1), ("c", 1), ("d", 1), ("e", 1), ("f", 1)],
            [("a", 1), ("b", 1), ("c", 2), ("d", 3), ("e", 5), ("f", 8), ("g", 13)],
        ]
        for distribution in distributions:
            coder = make(distribution)
            coder.build()
            codes = coder._codes
            self.assert_prefix_free(codes)
            self.assertEqual(
                weighted_path_length(codes),
                reference_wpl([freq for _, freq in distribution]),
            )

    def test_codes_are_sorted_by_code_point(self) -> None:
        coder = make([("👋", 2), ("가", 3), ("a", 1), ("\ue000", 4)])
        coder.build()
        symbols = [symbol for symbol, _, _ in coder._codes]
        self.assertEqual(symbols, sorted(symbols))
        self.assertEqual(symbols, [ord("a"), 0xAC00, 0xE000, 0x1F44B])

    def test_random_distributions_optimal_and_prefix_free(self) -> None:
        rng = random.Random(20261230)
        for _ in range(60):
            size = rng.randint(1, 24)
            symbols = rng.sample(range(0x20, 0x3000), size)
            freqs = [(symbol, rng.randint(1, 200)) for symbol in symbols]
            coder = make(freqs)
            coder.build()
            codes = coder._codes
            self.assert_prefix_free(codes)
            self.assertEqual(len(codes), size)
            self.assertEqual(
                weighted_path_length(codes),
                reference_wpl([freq for _, freq in freqs]),
            )
            if size > 1:
                # Kraft sum is exactly 1 (a single-symbol tree uses the "0" code).
                numerator = sum(1 << (40 - len(bits)) for _, _, bits in codes)
                self.assertEqual(numerator, 1 << 40)

    def test_random_round_trips(self) -> None:
        rng = random.Random(18018)
        for _ in range(50):
            size = rng.randint(1, 12)
            alphabet = [chr(code) for code in rng.sample(range(0x20, 0x3000), size)]
            text = "".join(rng.choice(alphabet) for _ in range(rng.randint(1, 60)))
            coder = make(None, text=text)
            coder.build()
            bits = coder.encode(None)
            self.assertEqual(coder.decode(bits), text)
            self.assertEqual(coder.encoded_bits, len(bits))
            self.assertEqual(coder.decoded_chars, len(text))

    def test_random_tokens_round_trip(self) -> None:
        rng = random.Random(777)
        alphabet = ["a", "b", "c", "가", "👋", "\ue000"]
        freqs = [(ord(symbol), rng.randint(1, 9)) for symbol in alphabet]
        coder = make(freqs)
        coder.build()
        for _ in range(30):
            token = "".join(rng.choice(alphabet) for _ in range(rng.randint(1, 25)))
            self.assertEqual(coder.decode(coder.encode(token)), token)

    def test_fibonacci_skewed_tree_has_no_recursion_issue(self) -> None:
        count = 70
        first, second = 1, 1
        freqs = []
        for index in range(count):
            symbol = chr(0x1200 + index)
            freqs.append((symbol, first))
            first, second = second, first + second
        coder = make(freqs)
        coder.build()
        codes = coder._codes
        self.assertEqual(len(codes), count)
        self.assert_prefix_free(codes)
        self.assertEqual(
            weighted_path_length(codes),
            reference_wpl([freq for _, freq in freqs]),
        )
        self.assertEqual(max(len(bits) for _, _, bits in codes), count - 1)
        lines = coder.tree_lines()
        self.assertEqual(len(lines), 2 * count - 1)
        self.assertEqual(lines[0], f"freq={sum(f for _, f in freqs)} internal")
        # Deepest line is indented by 2 * (count - 1) spaces + 2 for the leaf.
        deepest = max(len(line) - len(line.lstrip(" ")) for line in lines)
        self.assertEqual(deepest, 2 * (count - 1))

    def test_skewed_round_trip(self) -> None:
        freqs = [(chr(0x61 + i), 1 << i) for i in range(30)]
        coder = make(freqs)
        coder.build()
        text = "".join(chr(0x61 + i) for i in range(30))
        self.assertEqual(coder.decode(coder.encode(text)), text)
        # Deepest symbol is 'a' with frequency 1 and code length 29.
        self.assertEqual(coder.codes_lines()[0].split(": ")[-1], "0" * 29)

    def test_heap_comparison_count_on_ten_equal_symbols(self) -> None:
        coder = make([(chr(0x41 + i), 1) for i in range(10)])
        coder.build()
        self.assertEqual(coder.heap_pushes, 19)
        self.assertEqual(coder.heap_pops, 18)
        self.assertEqual(coder.merges, 9)
        self.assertGreater(coder.comparisons, 0)
        # Every code is 3 or 4 bits and prefix-free, weights total 10 * 3.4.
        self.assertEqual(weighted_path_length(coder._codes), reference_wpl([1] * 10))
        self.assertEqual(weighted_path_length(coder._codes), 34)


if __name__ == "__main__":
    unittest.main()
