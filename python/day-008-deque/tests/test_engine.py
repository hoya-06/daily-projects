"""Tests for running parsed scripts and collecting outputs and statistics."""

from __future__ import annotations

import unittest

from dequeops.engine import execute, format_contents
from dequeops.errors import ScriptError
from dequeops.script import Source, parse_script


def run(lines, backend="array", limit=None):
    return execute(parse_script(Source("s.dq", lines)), backend, limit)


class ExecuteOutputTests(unittest.TestCase):
    def test_pushes_print_nothing(self) -> None:
        result = run(["push_back a", "push_front b"])
        self.assertEqual(result.output, "")

    def test_pop_front_prints_value(self) -> None:
        result = run(["push_back a", "push_back b", "pop_front"])
        self.assertEqual(result.output, "a\n")

    def test_pop_back_prints_value(self) -> None:
        result = run(["push_back a", "push_back b", "pop_back"])
        self.assertEqual(result.output, "b\n")

    def test_peeks_print_without_removing(self) -> None:
        result = run(["push_back a", "push_back b", "peek_front", "peek_back", "size"])
        self.assertEqual(result.output, "a\nb\n2\n")

    def test_get_prints_value(self) -> None:
        result = run(["push_back a", "push_back b", "push_back c", "get 1"])
        self.assertEqual(result.output, "b\n")

    def test_size_and_empty(self) -> None:
        result = run(["empty", "push_back a", "empty", "size"])
        self.assertEqual(result.output, "true\nfalse\n1\n")

    def test_dump_format(self) -> None:
        result = run(["dump", "push_back a", "push_back b", "dump"])
        self.assertEqual(result.output, "[]\n[a, b]\n")

    def test_clear_empties(self) -> None:
        result = run(["push_back a", "clear", "size", "empty"])
        self.assertEqual(result.output, "0\ntrue\n")

    def test_both_backends_give_identical_output(self) -> None:
        lines = [
            "push_back a",
            "push_back b",
            "push_front z",
            "get 1",
            "dump",
            "pop_front",
            "pop_back",
            "peek_front",
            "size",
            "empty",
            "clear",
            "empty",
        ]
        array = run(lines, "array")
        linked = run(lines, "list")
        self.assertEqual(array.output, linked.output)


class ExecuteStatisticsTests(unittest.TestCase):
    def test_counts_operations_pushes_pops(self) -> None:
        result = run(
            [
                "push_back a",
                "push_front b",
                "pop_front",
                "peek_back",
                "size",
                "empty",
                "get 0",
                "dump",
            ]
        )
        self.assertEqual(result.operations, 8)
        self.assertEqual(result.pushes, 2)
        self.assertEqual(result.pops, 1)
        self.assertEqual(result.size, 1)
        self.assertEqual(result.contents, ["a"])

    def test_peak_size_tracks_maximum(self) -> None:
        result = run(
            [
                "push_back a",
                "push_back b",
                "push_back c",
                "pop_front",
                "pop_front",
                "push_back d",
            ]
        )
        self.assertEqual(result.peak_size, 3)
        self.assertEqual(result.size, 2)

    def test_peak_size_zero_for_empty_script(self) -> None:
        result = run([])
        self.assertEqual(result.peak_size, 0)
        self.assertEqual(result.operations, 0)
        self.assertEqual(result.output, "")

    def test_array_capacity_and_reallocations(self) -> None:
        lines = [f"push_back v{i}" for i in range(9)]
        result = run(lines, "array")
        self.assertEqual(result.capacity, 16)
        self.assertEqual(result.reallocations, 1)
        self.assertIsNone(result.nodes)
        self.assertEqual(result.backend, "array")

    def test_array_no_reallocation_within_initial_capacity(self) -> None:
        lines = [f"push_back v{i}" for i in range(8)]
        result = run(lines, "array")
        self.assertEqual(result.capacity, 8)
        self.assertEqual(result.reallocations, 0)

    def test_list_nodes_follow_final_size(self) -> None:
        result = run(
            ["push_back a", "push_front b", "pop_front", "push_back c"], "list"
        )
        self.assertEqual(result.backend, "list")
        self.assertIsNone(result.capacity)
        self.assertEqual(result.reallocations, 0)
        self.assertEqual(result.nodes, 2)

    def test_limit_recorded(self) -> None:
        result = run(["push_back a"], "array", limit=5)
        self.assertEqual(result.limit, 5)
        self.assertEqual(result.capacity, 5)

    def test_contents_is_final_state(self) -> None:
        result = run(["push_back a", "push_front z", "pop_back"])
        self.assertEqual(result.contents, ["z"])
        self.assertEqual(result.size, 1)


class ExecuteRuntimeErrorTests(unittest.TestCase):
    def test_pop_front_empty_position(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["# c", "  pop_front"])
        error = caught.exception
        self.assertEqual(error.message, "pop_front on an empty deque.")
        self.assertEqual((error.line, error.column), (2, 3))

    def test_pop_back_empty(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["pop_back"])
        self.assertEqual(caught.exception.message, "pop_back on an empty deque.")

    def test_peek_front_empty(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["peek_front"])
        self.assertEqual(caught.exception.message, "peek_front on an empty deque.")

    def test_peek_back_empty(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["peek_back"])
        self.assertEqual(caught.exception.message, "peek_back on an empty deque.")

    def test_get_out_of_range(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["push_back a", "push_back b", "get 2"])
        self.assertEqual(caught.exception.message, "index 2 is out of range for size 2.")
        self.assertEqual(caught.exception.line, 3)

    def test_get_negative_not_possible_after_parse(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["get -1"])
        self.assertEqual(
            caught.exception.message,
            "invalid index '-1': expected a non-negative integer.",
        )

    def test_capacity_exceeded_push_back(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["push_back a", "push_back b", "push_back c"], limit=2)
        self.assertEqual(
            caught.exception.message, "push_back exceeds the capacity of 2."
        )
        self.assertEqual(caught.exception.line, 3)

    def test_capacity_exceeded_push_front(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["push_front a", "push_front b"], limit=1)
        self.assertEqual(
            caught.exception.message, "push_front exceeds the capacity of 1."
        )

    def test_capacity_limit_applies_to_list_backend_too(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["push_back a", "push_back b"], "list", limit=1)
        self.assertEqual(
            caught.exception.message, "push_back exceeds the capacity of 1."
        )

    def test_failed_run_raises_before_output(self) -> None:
        with self.assertRaises(ScriptError):
            run(["push_back a", "pop_front", "pop_front"])

    def test_runtime_error_position_after_clear(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            run(["push_back a", "clear", "  pop_back"])
        self.assertEqual((caught.exception.line, caught.exception.column), (3, 3))

    def test_parse_error_wins_over_earlier_runtime_error(self) -> None:
        with self.assertRaises(ScriptError) as caught:
            execute(parse_script(Source("s.dq", ["pop_front", "bogus"])), "array")
        self.assertEqual(caught.exception.message, "unknown command 'bogus'.")
        self.assertEqual(caught.exception.line, 2)


class FormatContentsTests(unittest.TestCase):
    def test_empty(self) -> None:
        self.assertEqual(format_contents([]), "[]")

    def test_single(self) -> None:
        self.assertEqual(format_contents(["a"]), "[a]")

    def test_several(self) -> None:
        self.assertEqual(format_contents(["a", "안녕", "👋"]), "[a, 안녕, 👋]")
