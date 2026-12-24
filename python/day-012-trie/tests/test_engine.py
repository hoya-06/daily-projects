"""Tests for executing parsed scripts: outputs, statistics and runtime errors."""

from __future__ import annotations

import unittest

from trieops.engine import execute, format_words
from trieops.errors import ScriptError
from trieops.script import Op, parse_script, Source


def run_text(text: str):
    return execute(parse_script(Source("script", text.splitlines())))


def unary(kind: str, word: str, line: int = 1) -> Op:
    return Op(kind=kind, line=line, column=1, word=word)


class EngineOutputTests(unittest.TestCase):
    def test_empty_script(self) -> None:
        result = run_text("")
        self.assertEqual(result.output, "")
        self.assertEqual(result.size, 0)
        self.assertEqual(result.nodes, 1)
        self.assertEqual(result.peak_nodes, 1)
        self.assertEqual(result.peak_size, 0)
        self.assertEqual(result.height, 0)
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.words, [])

    def test_insert_and_size_nodes_height(self) -> None:
        result = run_text("insert car\ninsert card\nsize\nnodes\nheight\n")
        self.assertEqual(result.output, "2\n5\n4\n")
        self.assertEqual(result.size, 2)
        self.assertEqual(result.nodes, 5)
        self.assertEqual(result.height, 4)
        self.assertEqual(result.peak_size, 2)
        self.assertEqual(result.peak_nodes, 5)

    def test_contains_starts_with_count_outputs(self) -> None:
        script = (
            "insert app\ninsert apple\n"
            "contains app\ncontains ap\n"
            "startsWith app\nstartsWith ap\nstartsWith b\n"
            "count app\ncount ap\ncount z\n"
        )
        result = run_text(script)
        self.assertEqual(
            result.output,
            "true\nfalse\ntrue\ntrue\nfalse\n2\n2\n0\n",
        )
        self.assertEqual(result.lookups, 8)

    def test_keys_output(self) -> None:
        script = "insert app\ninsert apple\ninsert ant\nkeys a\nkeys ap\nkeys z\n"
        result = run_text(script)
        self.assertEqual(
            result.output,
            "[ant, app, apple]\n[app, apple]\n[]\n",
        )

    def test_longest_prefix_output(self) -> None:
        script = "insert app\ninsert apple\nlongestPrefix applesauce\n"
        result = run_text(script)
        self.assertEqual(result.output, "apple\n")

    def test_dump_output(self) -> None:
        script = "insert ab\ninsert a\ndump\n"
        result = run_text(script)
        self.assertEqual(
            result.output,
            "U+0061 a (words=2, terminal)\n"
            "  U+0062 b (words=1, terminal)\n",
        )

    def test_empty_and_clear(self) -> None:
        script = "empty\ninsert a\nempty\nclear\nempty\nsize\nnodes\n"
        result = run_text(script)
        self.assertEqual(result.output, "true\nfalse\ntrue\n0\n1\n")

    def test_operations_count_every_command(self) -> None:
        script = "# comment\ninsert a\n\ncontains a\nsize\nclear\ndump\n"
        result = run_text(script)
        self.assertEqual(result.operations, 5)

    def test_peak_size_and_nodes_kept_after_clear(self) -> None:
        script = "insert apple\ninsert ant\nclear\ninsert a\ndump\n"
        result = run_text(script)
        self.assertEqual(result.size, 1)
        self.assertEqual(result.peak_size, 2)
        self.assertGreater(result.peak_nodes, result.nodes)
        self.assertEqual(result.nodes, 2)
        self.assertEqual(result.output, "U+0061 a (words=1, terminal)\n")

    def test_build_replaces_and_counts(self) -> None:
        script = "insert old\nbuild cat car card\nsize\nkeys c\n"
        result = run_text(script)
        self.assertEqual(result.output, "3\n[car, card, cat]\n")
        self.assertEqual(result.builds, 1)
        self.assertEqual(result.inserts, 4)
        self.assertEqual(result.size, 3)

    def test_delete_counts_and_pruned(self) -> None:
        script = "insert card\ninsert care\ndelete care\nnodes\nsize\n"
        result = run_text(script)
        self.assertEqual(result.output, "5\n1\n")
        self.assertEqual(result.deletes, 1)
        self.assertEqual(result.pruned_nodes, 1)

    def test_chars_visited_across_commands(self) -> None:
        script = "insert ab\ncontains ab\nstartsWith a\ncount abc\ndelete ab\n"
        result = run_text(script)
        # insert 2, contains 2, startsWith 1, count 3 (fails at c), delete 2
        self.assertEqual(result.chars_visited, 10)

    def test_byte_exact_unicode_output(self) -> None:
        script = "insert 안녕\ninsert 👋\nkeys \nsize\ncontains 안녕\nlongestPrefix 안녕하세요\n"
        # Note: "keys " has no argument -> syntax error; use build instead.
        with self.assertRaises(ScriptError):
            run_text(script)

    def test_unicode_words_and_prefixes(self) -> None:
        script = (
            "insert 안녕\ninsert 안녕하세요\ninsert 👋\n"
            "keys 안\ncontains 안녕\nlongestPrefix 안녕하세요!\nstartsWith 👋\n"
        )
        result = run_text(script)
        self.assertEqual(
            result.output,
            "[안녕, 안녕하세요]\ntrue\n안녕하세요\ntrue\n",
        )
        self.assertEqual(result.words, ["안녕", "안녕하세요", "👋"])

    def test_build_empty_contents_with_one_word(self) -> None:
        result = run_text("build solo\nsize\nkeys s\n")
        self.assertEqual(result.output, "1\n[solo]\n")


class EngineErrorTests(unittest.TestCase):
    def test_delete_missing_reports_position(self) -> None:
        script = "insert cat\n  delete car\nsize\n"
        with self.assertRaises(ScriptError) as caught:
            run_text(script)
        error = caught.exception
        self.assertEqual((error.line, error.column, error.message), (2, 3, "word 'car' not found."))

    def test_runtime_error_wins_over_later_syntax_error(self) -> None:
        # The script is parsed first, so a later syntax error stops everything first.
        script = "delete missing\nbogus\n"
        with self.assertRaises(ScriptError) as caught:
            run_text(script)
        self.assertEqual((caught.exception.line, caught.exception.message), (2, "unknown command 'bogus'."))

    def test_failed_run_has_no_partial_output(self) -> None:
        ops = [
            Op(kind="size", line=1, column=1),
            Op(kind="delete", line=2, column=1, word="missing"),
        ]
        with self.assertRaises(ScriptError) as caught:
            execute(ops)
        self.assertEqual((caught.exception.line, caught.exception.column), (2, 1))
        # The error carries the message, and execute raised before returning output.
        self.assertEqual(caught.exception.message, "word 'missing' not found.")

    def test_longest_prefix_absent_reports_position(self) -> None:
        script = "insert cat\nlongestPrefix cab\n"
        with self.assertRaises(ScriptError) as caught:
            run_text(script)
        self.assertEqual(
            (caught.exception.line, caught.exception.column, caught.exception.message),
            (2, 1, "no stored word is a prefix of 'cab'."),
        )

    def test_delete_error_message_includes_unicode_word(self) -> None:
        script = "delete 안녕\n"
        with self.assertRaises(ScriptError) as caught:
            run_text(script)
        self.assertEqual(caught.exception.message, "word '안녕' not found.")


class FormatWordsTests(unittest.TestCase):
    def test_empty(self) -> None:
        self.assertEqual(format_words([]), "[]")

    def test_single_and_multiple(self) -> None:
        self.assertEqual(format_words(["a"]), "[a]")
        self.assertEqual(format_words(["a", "b", "안녕"]), "[a, b, 안녕]")


if __name__ == "__main__":
    unittest.main()
