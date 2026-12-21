"""Tests for running parsed scripts and collecting outputs and statistics."""

from __future__ import annotations

import unittest

from hashops.engine import execute, format_entries, format_keys, format_load_factor
from hashops.errors import ScriptError
from hashops.script import Source, parse_script


def run(lines, strategy="chaining", capacity=None):
    return execute(parse_script(Source("s.ht", lines)), strategy, capacity)


class OutputTests(unittest.TestCase):
    def test_put_prints_nothing(self) -> None:
        result = run(["put a 1", "put b 2"])
        self.assertEqual(result.output, "")
        self.assertEqual(result.size, 2)

    def test_get_prints_value(self) -> None:
        result = run(["put a 1", "get a"])
        self.assertEqual(result.output, "1\n")

    def test_get_overwritten_value(self) -> None:
        result = run(["put a 1", "put a 2", "get a"])
        self.assertEqual(result.output, "2\n")

    def test_has_prints_true_or_false(self) -> None:
        result = run(["put a 1", "has a", "has b"])
        self.assertEqual(result.output, "true\nfalse\n")

    def test_delete_prints_nothing(self) -> None:
        result = run(["put a 1", "delete a"])
        self.assertEqual(result.output, "")
        self.assertEqual(result.deletes, 1)

    def test_size_and_empty(self) -> None:
        result = run(["size", "empty", "put a 1", "size", "empty"])
        self.assertEqual(result.output, "0\ntrue\n1\nfalse\n")

    def test_clear(self) -> None:
        result = run(["put a 1", "clear", "size", "empty", "has a"])
        self.assertEqual(result.output, "0\ntrue\nfalse\n")

    def test_keys_sorted(self) -> None:
        result = run(["put b 2", "put a 1", "put 안녕 세상", "keys"])
        self.assertEqual(result.output, "[a, b, 안녕]\n")

    def test_keys_empty(self) -> None:
        result = run(["keys"])
        self.assertEqual(result.output, "[]\n")

    def test_load_prints_thousandths(self) -> None:
        result = run(["load", "put a 1", "load"])
        self.assertEqual(result.output, "0.000\n0.125\n")

    def test_hash_prints_16_hex_digits(self) -> None:
        result = run(["hash a", "hash 안녕"])
        self.assertEqual(result.output, "af63dc4c8601ec8c\nc350dc13bddecc69\n")

    def test_dump_chaining(self) -> None:
        # For capacity 4, "a" and "👋" both hash to bucket 0.
        result = run(["put a 1", "put 👋 2", "dump"], "chaining", 4)
        self.assertEqual(result.output, "0: 👋=2 -> a=1\n")

    def test_dump_probing_with_tombstone(self) -> None:
        result = run(
            ["put a 1", "put 👋 2", "delete a", "dump"], "probing", 4
        )
        self.assertEqual(result.output, "0: <tombstone>\n1: 👋=2\n")

    def test_dump_empty(self) -> None:
        result = run(["dump"])
        self.assertEqual(result.output, "")

    def test_both_strategies_share_operation_output_without_dump(self) -> None:
        script = [
            "put name Ada",
            "put lang Python",
            "put name Grace",
            "has lang",
            "get name",
            "keys",
            "size",
            "delete lang",
            "has lang",
            "load",
            "put 안녕 세상",
            "get 안녕",
            "hash 안녕",
            "keys",
        ]
        chaining = run(script, "chaining")
        probing = run(script, "probing")
        self.assertEqual(chaining.output, probing.output)
        self.assertEqual(chaining.size, probing.size)
        self.assertEqual(chaining.entries, probing.entries)


class FormattingTests(unittest.TestCase):
    def test_format_load_factor(self) -> None:
        self.assertEqual(format_load_factor(0), "0.000")
        self.assertEqual(format_load_factor(125), "0.125")
        self.assertEqual(format_load_factor(375), "0.375")
        self.assertEqual(format_load_factor(750), "0.750")
        self.assertEqual(format_load_factor(63), "0.063")

    def test_format_keys(self) -> None:
        self.assertEqual(format_keys([("a", "1"), ("b", "2")]), "[a, b]")
        self.assertEqual(format_keys([]), "[]")

    def test_format_entries(self) -> None:
        self.assertEqual(format_entries([("a", "1"), ("b", "2")]), "[a=1, b=2]")
        self.assertEqual(format_entries([]), "[]")


class StatisticsTests(unittest.TestCase):
    def test_counts(self) -> None:
        result = run([
            "put a 1",
            "put b 2",
            "put a 3",
            "has a",
            "has z",
            "get b",
            "delete b",
            "keys",
            "load",
            "dump",
        ], "chaining", 8)
        self.assertEqual(result.strategy, "chaining")
        self.assertEqual(result.capacity, 8)
        self.assertEqual(result.size, 1)
        self.assertEqual(result.peak_size, 2)
        self.assertEqual(result.operations, 10)
        self.assertEqual(result.puts, 3)
        self.assertEqual(result.overwrites, 1)
        self.assertEqual(result.deletes, 1)
        self.assertEqual(result.lookups, 3)
        self.assertEqual(result.entries, [("a", "3")])

    def test_peak_size_keeps_history(self) -> None:
        result = run(["put a 1", "put b 2", "delete a", "delete b", "size"])
        self.assertEqual(result.size, 0)
        self.assertEqual(result.peak_size, 2)

    def test_resizes_reported(self) -> None:
        lines = [f"put k{index} {index}" for index in range(7)]
        result = run(lines, "chaining", 4)
        self.assertEqual(result.capacity, 16)
        self.assertEqual(result.resizes, 2)
        self.assertEqual(result.size, 7)

    def test_chaining_stats_fields(self) -> None:
        result = run(["put a 1", "put 👋 2"], "chaining", 4)
        self.assertEqual(result.max_chain, 2)
        self.assertIsNone(result.max_probe)
        self.assertIsNone(result.tombstones)
        self.assertEqual(result.collisions, 1)
        self.assertEqual(result.probes, 1)
        self.assertEqual(result.buckets_used, 1)

    def test_probing_stats_fields(self) -> None:
        result = run(["put a 1", "put 👋 2"], "probing", 4)
        self.assertIsNone(result.max_chain)
        self.assertEqual(result.max_probe, 2)
        self.assertEqual(result.tombstones, 0)
        self.assertEqual(result.collisions, 1)
        self.assertEqual(result.probes, 3)
        self.assertEqual(result.buckets_used, 2)

    def test_probing_tombstone_stats(self) -> None:
        result = run(
            ["put a 1", "put 👋 2", "delete a", "put c 3"], "probing", 4
        )
        self.assertEqual(result.tombstones, 1)
        self.assertEqual(result.size, 2)
        self.assertEqual(result.buckets_used, 2)

    def test_load_thousandths_in_result(self) -> None:
        result = run(["put a 1", "put b 2", "put c 3"], "chaining", 8)
        self.assertEqual(result.load_thousandths, 375)

    def test_default_strategy_is_chaining(self) -> None:
        result = execute(parse_script(Source("s.ht", ["put a 1"])))
        self.assertEqual(result.strategy, "chaining")

    def test_initial_capacity_argument(self) -> None:
        self.assertEqual(run(["size"], "probing", 32).capacity, 32)


class RuntimeErrorTests(unittest.TestCase):
    def test_get_missing_key(self) -> None:
        with self.assertRaises(ScriptError) as context:
            run(["put a 1", "  get missing"])
        self.assertEqual(context.exception.line, 2)
        self.assertEqual(context.exception.column, 3)
        self.assertEqual(context.exception.message, "key 'missing' not found.")

    def test_delete_missing_key(self) -> None:
        with self.assertRaises(ScriptError) as context:
            run(["delete ghost"], "chaining")
        self.assertEqual(context.exception.line, 1)
        self.assertEqual(context.exception.column, 1)
        self.assertEqual(context.exception.message, "key 'ghost' not found.")

    def test_get_after_delete(self) -> None:
        with self.assertRaises(ScriptError) as context:
            run(["put a 1", "delete a", "get a"], "probing")
        self.assertEqual(context.exception.line, 3)
        self.assertEqual(context.exception.message, "key 'a' not found.")

    def test_syntax_error_wins_over_earlier_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as context:
            run(["get missing", "bogus"])
        self.assertEqual(context.exception.line, 2)
        self.assertEqual(context.exception.message, "unknown command 'bogus'.")

    def test_failed_run_raises_without_returning_partial_output(self) -> None:
        with self.assertRaises(ScriptError):
            run(["get a", "size"])

    def test_runtime_error_reports_position_of_command_in_code_points(self) -> None:
        with self.assertRaises(ScriptError) as context:
            run(["  put 안녕 세상", "\t get 없는키"])
        self.assertEqual(context.exception.line, 2)
        self.assertEqual(context.exception.column, 3)
        self.assertEqual(context.exception.message, "key '없는키' not found.")

    def test_both_strategies_report_the_same_missing_key_message(self) -> None:
        for strategy in ("chaining", "probing"):
            with self.assertRaises(ScriptError) as context:
                run(["has a", "get a"], strategy)
            self.assertEqual(context.exception.message, "key 'a' not found.")
            self.assertEqual(context.exception.line, 2)


if __name__ == "__main__":
    unittest.main()
