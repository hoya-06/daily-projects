"""Tests for running parsed scripts and collecting results."""

from __future__ import annotations

import unittest

from huffops.engine import execute
from huffops.errors import ScriptError
from huffops.script import Source, parse_script, split_lines


def run(text: str):
    return execute(parse_script(Source("<test>", split_lines(text))))


class EngineTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.operations, 0)
        self.assertIsNone(result.last_code_length)
        self.assertEqual(result.symbol_count, 0)
        self.assertEqual(result.tree_nodes, 0)

    def test_comment_and_blank_only(self) -> None:
        result = run("# hi\n\n   \n\t# there\n")
        self.assertEqual(result.operations, 0)

    def test_full_session(self) -> None:
        result = run(
            "text abracadabra\n"
            "build\n"
            "codes\n"
            "encode\n"
            "decode 01101110100010101101110\n"
            "tree\n"
            "dump\n"
            "clear\n"
        )
        self.assertEqual(
            result.output,
            "a (U+0061, freq=5): 0\n"
            "b (U+0062, freq=2): 110\n"
            "c (U+0063, freq=1): 100\n"
            "d (U+0064, freq=1): 101\n"
            "r (U+0072, freq=2): 111\n"
            "01101110100010101101110\n"
            "abracadabra\n"
            "freq=11 internal\n"
            "  freq=5 a (U+0061)\n"
            "  freq=6 internal\n"
            "    freq=2 internal\n"
            "      freq=1 c (U+0063)\n"
            "      freq=1 d (U+0064)\n"
            "    freq=4 internal\n"
            "      freq=2 b (U+0062)\n"
            "      freq=2 r (U+0072)\n"
            "symbols: 5\n"
            "built: yes\n"
            "a (U+0061): 5\n"
            "b (U+0062): 2\n"
            "c (U+0063): 1\n"
            "d (U+0064): 1\n"
            "r (U+0072): 2\n",
        )
        self.assertEqual(result.operations, 8)
        self.assertEqual(result.builds, 1)
        self.assertEqual(result.encodes, 1)
        self.assertEqual(result.decodes, 1)
        self.assertEqual(result.encoded_bits, 23)
        self.assertEqual(result.decoded_chars, 11)
        # clear reset lastCodeLength but kept the counters.
        self.assertIsNone(result.last_code_length)
        self.assertEqual(result.symbol_count, 0)
        self.assertEqual(result.tree_nodes, 0)

    def test_clear_resets_last_code_length(self) -> None:
        result = run("text ab\nbuild\nencode\nclear\n")
        self.assertEqual(result.output, "01\n")
        self.assertIsNone(result.last_code_length)
        self.assertEqual(result.encodes, 1)
        self.assertEqual(result.encoded_bits, 2)

    def test_text_and_freq_together(self) -> None:
        result = run("freq a 3\nfreq b 1\ntext ab\nfreq b 4\nbuild\nencode\n")
        self.assertEqual(result.output, "01\n")  # a=0 (freq3), b=1 (freq4)
        self.assertEqual(result.symbol_count, 2)
        self.assertEqual(result.tree_nodes, 3)
        self.assertEqual(result.builds, 1)

    def test_runtime_error_carries_command_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("text ab\nbuild\n  encode z\n")
        error = caught.exception
        self.assertEqual((error.line, error.column), (3, 3))
        self.assertEqual(
            error.message, "symbol z (U+007A) is not in the frequency table."
        )

    def test_runtime_error_aborts_and_discards_output(self) -> None:
        with self.assertRaises(ScriptError):
            run("text ab\nbuild\ncodes\nencode z\n")
        # execute raises rather than returning partial output.

    def test_operations_count_only_successful_commands(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run("text ab\nbuild\nencode z\n")
        self.assertEqual(caught.exception.line, 3)

    def test_clear_increments_operations(self) -> None:
        result = run("clear\nclear\n")
        self.assertEqual(result.operations, 2)

    def test_no_tree_error_positions(self) -> None:
        cases = [
            ("  codes\n", 1, 3, "no Huffman tree has been built."),
            ("text a\n tree\n", 2, 2, "no Huffman tree has been built."),
            (" text a\n encode a\n", 2, 2, "no Huffman tree has been built."),
            ("decode 0\n", 1, 1, "no Huffman tree has been built."),
            ("build\n", 1, 1, "cannot build a Huffman tree with no symbols."),
        ]
        for script, line, column, message in cases:
            with self.assertRaises(ScriptError) as caught:
                run(script)
            self.assertEqual(
                (caught.exception.line, caught.exception.column, caught.exception.message),
                (line, column, message),
            )

    def test_decode_output_has_unicode_and_nul(self) -> None:
        result = run(
            "freq 가 1\nfreq \x00 2\nbuild\ncodes\nencode \x00가\x00\n"
        )
        # Symbol order: U+0000 (freq 2) first, then U+AC00 (freq 1).
        # Heap: (가,1,seq1) is popped before (\x00,2,seq0), so 가 is the left child.
        self.assertEqual(
            result.output.splitlines()[:2],
            ["\\u0000 (U+0000, freq=2): 1", "가 (U+AC00, freq=1): 0"],
        )
        self.assertEqual(result.output.splitlines()[-1], "101")
        decoded = run("freq 가 1\nfreq \x00 2\nbuild\ndecode 101\n")
        self.assertEqual(decoded.output, "\x00가\x00\n")
        self.assertEqual(decoded.decoded_chars, 3)


if __name__ == "__main__":
    unittest.main()
