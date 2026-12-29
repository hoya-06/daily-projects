"""Tests for the Levenshtein DP solver, alignment and reconstruction."""

from __future__ import annotations

import functools
import random
import unittest

from editops.editdistance import (
    DELETE,
    INSERT,
    KEEP,
    MAX_CELLS,
    MAX_COST,
    MAX_TABLE_CELLS,
    REPLACE,
    EditDistance,
    Step,
    format_row,
)
from editops.errors import EditError


def make(a: str, b: str, costs=(1, 1, 1)) -> EditDistance:
    solver = EditDistance()
    solver.set_a(a)
    solver.set_b(b)
    solver.set_costs(*costs)
    return solver


def apply_steps(steps, ins: int, dele: int, sub: int):
    """Applies an edit script to its source and returns (target, cost)."""
    out = []
    cost = 0
    for step in steps:
        if step.kind == KEEP:
            assert step.source == step.target
            out.append(step.source)
        elif step.kind == REPLACE:
            assert step.source != step.target
            out.append(step.target)
            cost += sub
        elif step.kind == DELETE:
            assert step.target is None
            cost += dele
        else:
            assert step.source is None
            out.append(step.target)
            cost += ins
    return "".join(out), cost


def reference(a: str, b: str, ins: int, dele: int, sub: int) -> int:
    """Independent memoized top-down reference for weighted edit distance."""

    @functools.lru_cache(maxsize=None)
    def rec(i: int, j: int) -> int:
        if i == len(a):
            return (len(b) - j) * ins
        if j == len(b):
            return (len(a) - i) * dele
        best = rec(i + 1, j) + dele
        insert = rec(i, j + 1) + ins
        if insert < best:
            best = insert
        diag = rec(i + 1, j + 1) + (0 if a[i] == b[j] else sub)
        if diag < best:
            best = diag
        return best

    return rec(0, 0)


class BasicDistanceTests(unittest.TestCase):
    def test_kitten_sitting(self) -> None:
        solver = make("kitten", "sitting")
        self.assertEqual(solver.distance(), "3")
        self.assertEqual(solver.last_distance, 3)

    def test_identical_strings(self) -> None:
        for text in ("", "a", "abc", "안녕하세요", "👋👋"):
            self.assertEqual(make(text, text).distance(), "0")

    def test_both_empty(self) -> None:
        self.assertEqual(make("", "").distance(), "0")

    def test_insert_only(self) -> None:
        self.assertEqual(make("", "abc").distance(), "3")

    def test_delete_only(self) -> None:
        self.assertEqual(make("abc", "").distance(), "3")

    def test_single_substitution(self) -> None:
        self.assertEqual(make("a", "b").distance(), "1")

    def test_hangul_code_points(self) -> None:
        # Three Hangul syllables: '안녕하' -> '안녕히' is one replacement.
        self.assertEqual(make("안녕하", "안녕히").distance(), "1")

    def test_emoji_are_single_code_points(self) -> None:
        # 👋 is U+1F44B, one code point (a surrogate pair in UTF-16).
        solver = make("a👋b", "a👍b")
        self.assertEqual(solver.distance(), "1")
        self.assertEqual(solver.len_a, 3)
        self.assertEqual(solver.len_b, 3)

    def test_u_e000_and_emoji_are_distinct_code_points(self) -> None:
        solver = make("\ue000", "👋")
        self.assertEqual(solver.distance(), "1")
        table = make("\ue000", "👋").table()
        self.assertEqual(table, ["0: 0 1", "1(\ue000): 1 1"])

    def test_embedded_nul_is_a_code_point(self) -> None:
        solver = make("a\x00b", "a\x00c")
        self.assertEqual(solver.distance(), "1")
        solver = make("a\x00b", "ab")
        self.assertEqual(solver.distance(), "1")

    def test_weighted_costs(self) -> None:
        # Two substitutions at 4 each = 8, one insert at 2 + ... = 10 for kitten.
        self.assertEqual(make("kitten", "sitting", (2, 3, 4)).distance(), "10")

    def test_substitution_cheaper_than_delete_insert(self) -> None:
        solver = make("ab", "cd", (5, 7, 3))
        self.assertEqual(solver.distance(), "6")
        steps = solver._backtrack(solver._build_table()[0], 2, 2)
        self.assertEqual([s.kind for s in steps], [REPLACE, REPLACE])

    def test_delete_insert_cheaper_than_substitution(self) -> None:
        solver = make("ab", "cd", (1, 1, 10))
        self.assertEqual(solver.distance(), "4")

    def test_zero_costs(self) -> None:
        self.assertEqual(make("abc", "xyz", (0, 0, 0)).distance(), "0")
        self.assertEqual(make("abc", "", (5, 0, 5)).distance(), "0")

    def test_free_insertions(self) -> None:
        self.assertEqual(make("abc", "abcabc", (0, 5, 5)).distance(), "0")


class AlignmentAndScriptTests(unittest.TestCase):
    def test_kitten_sitting_alignment(self) -> None:
        self.assertEqual(
            make("kitten", "sitting").align(),
            [
                "source: k i t t e n -",
                "symbol: * | | | * | >",
                "target: s i t t i n g",
            ],
        )

    def test_kitten_sitting_ops(self) -> None:
        self.assertEqual(
            make("kitten", "sitting").ops_lines(),
            [
                "1: replace k->s",
                "2: keep i",
                "3: keep t",
                "4: keep t",
                "5: replace e->i",
                "6: keep n",
                "7: insert g",
            ],
        )

    def test_kitten_sitting_table(self) -> None:
        self.assertEqual(
            make("kitten", "sitting").table(),
            [
                "0: 0 1 2 3 4 5 6 7",
                "1(k): 1 1 2 3 4 5 6 7",
                "2(i): 2 2 1 2 3 4 5 6",
                "3(t): 3 3 2 1 2 3 4 5",
                "4(t): 4 4 3 2 1 2 3 4",
                "5(e): 5 5 4 3 2 2 3 4",
                "6(n): 6 6 5 4 3 3 2 3",
            ],
        )

    def test_empty_alignment(self) -> None:
        solver = make("", "")
        self.assertEqual(solver.align(), ["source:", "symbol:", "target:"])
        self.assertEqual(solver.ops_lines(), [])
        self.assertEqual(solver.table(), ["0: 0"])

    def test_insert_alignment(self) -> None:
        solver = make("", "abc")
        self.assertEqual(
            solver.align(),
            ["source: - - -", "symbol: > > >", "target: a b c"],
        )
        self.assertEqual(
            solver.ops_lines(),
            ["1: insert a", "2: insert b", "3: insert c"],
        )
        self.assertEqual(solver.table(), ["0: 0 1 2 3"])

    def test_delete_alignment(self) -> None:
        solver = make("abc", "")
        self.assertEqual(
            solver.align(),
            ["source: a b c", "symbol: < < <", "target: - - -"],
        )
        self.assertEqual(
            solver.ops_lines(),
            ["1: delete a", "2: delete b", "3: delete c"],
        )
        self.assertEqual(solver.table(), ["0: 0", "1(a): 1", "2(b): 2", "3(c): 3"])

    def test_identical_alignment_all_keeps(self) -> None:
        solver = make("abc", "abc")
        self.assertEqual(
            solver.align(),
            ["source: a b c", "symbol: | | |", "target: a b c"],
        )
        self.assertEqual(
            solver.ops_lines(),
            ["1: keep a", "2: keep b", "3: keep c"],
        )

    def test_unicode_alignment_keeps_code_point_columns(self) -> None:
        solver = make("안녕👋", "안녕-")
        self.assertEqual(solver.distance(), "1")
        self.assertEqual(
            solver.align(),
            ["source: 안 녕 👋", "symbol: | | *", "target: 안 녕 -"],
        )
        self.assertEqual(
            solver.ops_lines(),
            ["1: keep 안", "2: keep 녕", "3: replace 👋->-"],
        )

    def test_table_row_label_with_emoji(self) -> None:
        self.assertEqual(
            make("👋", "a").table(),
            ["0: 0 1", "1(👋): 1 1"],
        )

    def test_format_row(self) -> None:
        self.assertEqual(format_row("A", ["a", "b"]), "A: a b")
        self.assertEqual(format_row("A", []), "A:")


class TieBreakTests(unittest.TestCase):
    def test_diagonal_wins_over_delete_and_insert(self) -> None:
        # ab -> ba unit costs: two replaces (diagonal) beat delete+insert.
        solver = make("ab", "ba")
        self.assertEqual(solver.distance(), "2")
        self.assertEqual(
            solver.ops_lines(),
            ["1: replace a->b", "2: replace b->a"],
        )

    def test_keep_a_then_insert(self) -> None:
        # At (1,2) the diagonal keep ties with the insert; diagonal wins.
        solver = make("a", "aa")
        self.assertEqual(solver.align(), ["source: - a", "symbol: > |", "target: a a"])
        self.assertEqual(solver.ops_lines(), ["1: insert a", "2: keep a"])
        self.assertEqual(make("a", "ba").align(), ["source: - a", "symbol: > |", "target: b a"])

    def test_keep_a_then_delete(self) -> None:
        # At (2,1) the diagonal keep ties with the delete; diagonal wins.
        solver = make("aa", "a")
        self.assertEqual(solver.align(), ["source: a a", "symbol: < |", "target: - a"])
        self.assertEqual(solver.ops_lines(), ["1: delete a", "2: keep a"])
        self.assertEqual(make("ba", "a").align(), ["source: b a", "symbol: < |", "target: - a"])
        self.assertEqual(make("ab", "b").align(), ["source: a b", "symbol: < |", "target: - b"])

    def test_delete_chosen_before_insert_when_they_tie(self) -> None:
        # ab -> ba, sub 10, ins 1, del 1: insert b, keep a, delete b.
        solver = make("ab", "ba", (1, 1, 10))
        self.assertEqual(solver.distance(), "2")
        self.assertEqual(
            solver.align(),
            ["source: - a b", "symbol: > | <", "target: b a -"],
        )
        self.assertEqual(
            solver.ops_lines(),
            ["1: insert b", "2: keep a", "3: delete b"],
        )

    def test_zero_cost_tie_prefers_replace_over_delete(self) -> None:
        # All costs 0: at (2,1) diagonal wins over delete, then (1,0) deletes.
        solver = make("ab", "a", (0, 0, 0))
        self.assertEqual(solver.distance(), "0")
        self.assertEqual(
            solver.ops_lines(),
            ["1: delete a", "2: replace b->a"],
        )

    def test_zero_cost_tie_keeps_equal_characters(self) -> None:
        solver = make("ba", "a", (0, 0, 0))
        self.assertEqual(
            solver.ops_lines(),
            ["1: delete b", "2: keep a"],
        )

    def test_substitution_equal_to_delete_plus_insert_prefers_diagonal(self) -> None:
        solver = make("ab", "cd", (1, 1, 2))
        self.assertEqual(solver.distance(), "4")
        self.assertEqual(
            solver.ops_lines(),
            ["1: replace a->c", "2: replace b->d"],
        )

    def test_adjacent_swapped_word_with_expensive_substitution(self) -> None:
        solver = make("xy", "yx", (1, 1, 10))
        self.assertEqual(solver.distance(), "2")
        self.assertEqual(
            solver.align(),
            ["source: - x y", "symbol: > | <", "target: y x -"],
        )


class DumpAndStateTests(unittest.TestCase):
    def test_default_dump(self) -> None:
        self.assertEqual(
            EditDistance().dump_lines(),
            ["A:", "B:", "costs: 1 1 1"],
        )

    def test_dump_sequences_and_costs(self) -> None:
        solver = make("ab", "안👋", (2, 3, 4))
        self.assertEqual(
            solver.dump_lines(),
            ["A: a b", "B: 안 👋", "costs: 2 3 4"],
        )

    def test_set_without_argument_empties_sequence(self) -> None:
        solver = make("abc", "def")
        solver.set_a(None)
        solver.set_b(None)
        self.assertEqual((solver.a, solver.b), ("", ""))
        self.assertEqual((solver.len_a, solver.len_b), (0, 0))

    def test_clear_a_and_clear_b(self) -> None:
        solver = make("abc", "def", (2, 3, 4))
        solver.distance()
        solver.clear_a()
        self.assertEqual((solver.a, solver.b), ("", "def"))
        self.assertEqual(solver.last_distance, 12)
        solver.clear_b()
        self.assertEqual((solver.a, solver.b), ("", ""))
        self.assertEqual((solver.ins_cost, solver.del_cost, solver.sub_cost), (2, 3, 4))

    def test_clear_resets_sequences_costs_and_last_but_keeps_counters(self) -> None:
        solver = make("kitten", "sitting", (2, 3, 4))
        solver.distance()
        solver.clear()
        self.assertEqual((solver.a, solver.b), ("", ""))
        self.assertEqual((solver.ins_cost, solver.del_cost, solver.sub_cost), (1, 1, 1))
        self.assertIsNone(solver.last_distance)
        self.assertEqual((solver.runs, solver.dp_cells, solver.comparisons), (1, 56, 42))
        self.assertEqual(
            (solver.matches, solver.substitutions, solver.deletions, solver.insertions),
            (4, 2, 0, 1),
        )

    def test_last_distance_survives_state_changes(self) -> None:
        solver = make("a", "b")
        solver.distance()
        solver.set_a("xyz")
        solver.set_b("")
        solver.set_costs(5, 5, 5)
        self.assertEqual(solver.last_distance, 1)
        self.assertEqual(solver.distance(), "15")
        self.assertEqual(solver.last_distance, 15)


class CounterTests(unittest.TestCase):
    def test_kitten_counters(self) -> None:
        solver = make("kitten", "sitting")
        self.assertEqual(solver.distance(), "3")
        self.assertEqual(solver.runs, 1)
        self.assertEqual(solver.dp_cells, 7 * 8)
        self.assertEqual(solver.comparisons, 6 * 7)
        self.assertEqual(solver.matches, 4)
        self.assertEqual(solver.substitutions, 2)
        self.assertEqual(solver.deletions, 0)
        self.assertEqual(solver.insertions, 1)

    def test_all_commands_are_runs(self) -> None:
        solver = make("kitten", "sitting", (2, 3, 4))
        solver.distance()
        solver.align()
        solver.ops_lines()
        solver.table()
        self.assertEqual(solver.runs, 4)
        self.assertEqual(solver.dp_cells, 4 * 56)
        self.assertEqual(solver.comparisons, 4 * 42)
        self.assertEqual(
            (solver.matches, solver.substitutions, solver.deletions, solver.insertions),
            (16, 8, 0, 4),
        )
        self.assertEqual(solver.last_distance, 10)

    def test_empty_sequences_counteraries(self) -> None:
        solver = make("", "abc")
        solver.distance()
        self.assertEqual(solver.runs, 1)
        self.assertEqual(solver.dp_cells, 4)
        self.assertEqual(solver.comparisons, 0)
        self.assertEqual(solver.insertions, 3)
        self.assertEqual(solver.matches, 0)

    def test_no_counters_on_failed_table_limit(self) -> None:
        solver = make("a" * 199, "b" * 10)
        with self.assertRaises(EditError):
            solver.table()
        self.assertEqual(solver.runs, 0)
        self.assertEqual(solver.dp_cells, 0)
        self.assertEqual(solver.comparisons, 0)
        self.assertIsNone(solver.last_distance)

    def test_no_counters_on_failed_cell_cap(self) -> None:
        solver = make("a" * 2000, "b" * 2000)
        with self.assertRaises(EditError):
            solver.distance()
        self.assertEqual((solver.runs, solver.dp_cells, solver.comparisons), (0, 0, 0))
        self.assertIsNone(solver.last_distance)


class LimitTests(unittest.TestCase):
    def test_cell_cap_message(self) -> None:
        solver = make("a" * 2000, "b" * 2000)
        with self.assertRaises(EditError) as caught:
            solver.distance()
        self.assertEqual(
            str(caught.exception),
            "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.",
        )

    def test_cell_cap_exact_boundary_allowed(self) -> None:
        # 2000 x 2000 = 4,000,000 cells is exactly at the cap and succeeds.
        solver = make("a" * 1999, "b" * 1999)
        self.assertEqual(solver.distance(), "1999")
        self.assertEqual(solver.runs, 1)
        self.assertEqual(solver.dp_cells, MAX_CELLS)
        self.assertEqual(solver.comparisons, 1999 * 1999)
        self.assertEqual(solver.substitutions, 1999)

    def test_cell_cap_exact_over_by_one(self) -> None:
        solver = make("", "b" * 4000000)
        with self.assertRaises(EditError) as caught:
            solver.distance()
        self.assertEqual(
            str(caught.exception),
            "DP table needs 1 x 4000001 = 4000001 cells, exceeding the 4000000-cell limit.",
        )

    def test_cell_cap_check_boundary(self) -> None:
        EditDistance.check_cell_cap(1, 4000000, 4000000)
        with self.assertRaises(EditError):
            EditDistance.check_cell_cap(1, 4000001, 4000001)

    def test_table_printed_limit_message(self) -> None:
        solver = make("a" * 199, "b" * 10)
        with self.assertRaises(EditError) as caught:
            solver.table()
        self.assertEqual(
            str(caught.exception),
            "table output is limited to 2000 cells (this table needs 2200).",
        )

    def test_table_printed_limit_exact_boundary_allowed(self) -> None:
        solver = make("a" * 199, "b" * 9)
        lines = solver.table()
        self.assertEqual(len(lines), 200)
        self.assertEqual(solver.runs, 1)
        self.assertEqual(solver.dp_cells, 10 * 200)

    def test_table_cell_cap_checked_before_printed_limit(self) -> None:
        solver = make("a" * 2000, "b" * 2000)
        with self.assertRaises(EditError) as caught:
            solver.table()
        self.assertEqual(
            str(caught.exception),
            "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.",
        )

    def test_max_cost_boundary_is_accepted(self) -> None:
        solver = make("a", "b", (MAX_COST, MAX_COST, MAX_COST))
        self.assertEqual(solver.distance(), str(MAX_COST))

    def test_large_distance_fits_in_signed_64_bit(self) -> None:
        # A single delete of a cost-1e9 character repeated 3 times.
        solver = make("abc", "", (1, MAX_COST, 1))
        self.assertEqual(solver.distance(), str(3 * MAX_COST))


class RandomReferenceTests(unittest.TestCase):
    def test_random_instances_against_reference(self) -> None:
        rng = random.Random(20261229)
        alphabets = ["ab", "abc", "a가👋", "ab\ue000\x00"]
        checked = 0
        for _ in range(220):
            alphabet = rng.choice(alphabets)
            a = "".join(rng.choice(alphabet) for _ in range(rng.randint(0, 6)))
            b = "".join(rng.choice(alphabet) for _ in range(rng.randint(0, 6)))
            ins = rng.choice([0, 1, 2, 3, 5])
            dele = rng.choice([0, 1, 2, 3, 5])
            sub = rng.choice([0, 1, 2, 3, 5])
            solver = make(a, b, (ins, dele, sub))
            distance_text = solver.distance()
            expected = reference(a, b, ins, dele, sub)
            self.assertEqual(distance_text, str(expected), (a, b, ins, dele, sub))
            self.assertEqual(solver.last_distance, expected)

            solver = make(a, b, (ins, dele, sub))
            dp, m, n = solver._build_table()
            steps = solver._backtrack(dp, m, n)
            target, cost = apply_steps(steps, ins, dele, sub)
            self.assertEqual(target, b, (a, b, ins, dele, sub))
            self.assertEqual(cost, expected, (a, b, ins, dele, sub))

            # Every non-gap source code point appears once, in order.
            source = "".join(s.source for s in steps if s.source is not None)
            self.assertEqual(source, a)
            checked += 1
        self.assertEqual(checked, 220)

    def test_random_alignment_rows_match_script(self) -> None:
        rng = random.Random(77)
        for _ in range(60):
            a = "".join(rng.choice("ab가") for _ in range(rng.randint(0, 5)))
            b = "".join(rng.choice("ab가") for _ in range(rng.randint(0, 5)))
            solver = make(a, b)
            rows = solver.align()
            ops = make(a, b).ops_lines()
            source_tokens = rows[0].split(": ", 1)[1].split(" ") if a or b else []
            symbol_tokens = rows[1].split(": ", 1)[1].split(" ") if a or b else []
            target_tokens = rows[2].split(": ", 1)[1].split(" ") if a or b else []
            self.assertEqual(len(source_tokens), len(ops))
            self.assertEqual(len(symbol_tokens), len(ops))
            self.assertEqual(len(target_tokens), len(ops))
            for index, (s, sym, t) in enumerate(
                zip(source_tokens, symbol_tokens, target_tokens), start=1
            ):
                self.assertTrue(ops[index - 1].startswith(f"{index}: "))
                if sym == "|":
                    self.assertEqual(s, t)
                elif sym == "*":
                    self.assertNotEqual(s, t)
                elif sym == "<":
                    self.assertEqual(t, "-")
                else:
                    self.assertEqual(sym, ">")
                    self.assertEqual(s, "-")


if __name__ == "__main__":
    unittest.main()
