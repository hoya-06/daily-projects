"""Tests for the disjoint-set union, the hand-written merge sort and Kruskal."""

from __future__ import annotations

import random
import unittest

from dsuops.dsu import MAX_WEIGHT, DisjointSetUnion
from dsuops.errors import DsuError


def with_vertices(*names: str) -> DisjointSetUnion:
    dsu = DisjointSetUnion()
    for name in names:
        dsu.add(name)
    return dsu


def reference_mst(names, edges):
    """Independent Kruskal used only to check totals on random graphs."""
    index = {name: position for position, name in enumerate(names)}
    parent = list(range(len(names)))

    def find(node):
        while parent[node] != node:
            parent[node] = parent[parent[node]]
            node = parent[node]
        return node

    ordered = sorted(
        edges,
        key=lambda item: (
            item[2],
            min(item[0], item[1]),
            max(item[0], item[1]),
        ),
    )
    total = 0
    accepted = []
    for left, right, weight in ordered:
        root_left = find(index[left])
        root_right = find(index[right])
        if root_left == root_right:
            continue
        parent[root_left] = root_right
        total += weight
        accepted.append((min(left, right), max(left, right), weight))
    return total, accepted


class BasicStateTests(unittest.TestCase):
    def test_empty_state(self) -> None:
        dsu = DisjointSetUnion()
        self.assertEqual(dsu.vertex_count, 0)
        self.assertEqual(dsu.edge_count, 0)
        self.assertEqual(dsu.component_count, 0)
        self.assertIsNone(dsu.last_mst_weight)
        self.assertEqual(
            (dsu.adds, dsu.unions, dsu.noops, dsu.finds, dsu.find_steps),
            (0, 0, 0, 0, 0),
        )
        self.assertEqual(
            (dsu.path_compressions, dsu.mst_runs, dsu.sorts, dsu.comparisons),
            (0, 0, 0, 0),
        )
        self.assertEqual((dsu.edges_examined, dsu.edges_accepted), (0, 0))

    def test_add_creates_singleton(self) -> None:
        dsu = DisjointSetUnion()
        dsu.add("a")
        dsu.add("b")
        self.assertEqual(dsu.vertex_count, 2)
        self.assertEqual(dsu.component_count, 2)
        self.assertEqual(dsu.parent, [0, 1])
        self.assertEqual(dsu.sizes, [1, 1])
        self.assertEqual(dsu.adds, 2)
        self.assertEqual(dsu.names, ["a", "b"])

    def test_add_duplicate_is_rejected(self) -> None:
        dsu = with_vertices("a", "b")
        with self.assertRaises(DsuError) as caught:
            dsu.add("a")
        self.assertEqual(str(caught.exception), "vertex 'a' already exists.")
        self.assertEqual(dsu.vertex_count, 2)
        self.assertEqual(dsu.adds, 2)

    def test_vertices_keep_insertion_order(self) -> None:
        dsu = with_vertices("c", "a", "b")
        self.assertEqual(dsu.names, ["c", "a", "b"])
        self.assertEqual(dsu.parent, [0, 1, 2])

    def test_missing_vertex_messages(self) -> None:
        dsu = with_vertices("a")
        for call in (
            lambda: dsu.find("z"),
            lambda: dsu.union("a", "z"),
            lambda: dsu.same("z", "a"),
            lambda: dsu.size_of("z"),
            lambda: dsu.add_edge("z", "a", 1),
            lambda: dsu.add_edge("a", "z", 1),
        ):
            with self.assertRaises(DsuError) as caught:
                call()
            self.assertEqual(str(caught.exception), "vertex 'z' does not exist.")

    def test_missing_vertex_in_first_argument_wins(self) -> None:
        dsu = with_vertices("b")
        with self.assertRaises(DsuError) as caught:
            dsu.union("x", "y")
        self.assertEqual(str(caught.exception), "vertex 'x' does not exist.")
        self.assertEqual(dsu.finds, 0)

    def test_unicode_names_are_distinct(self) -> None:
        dsu = with_vertices("a", "A", "가", "👋", "\ue000", "a\u0000b", "a\u0000c")
        self.assertEqual(dsu.vertex_count, 7)
        self.assertEqual(dsu.components()[0][0], "A")
        with self.assertRaises(DsuError):
            dsu.add("가")


class FindTests(unittest.TestCase):
    def test_find_singleton(self) -> None:
        dsu = with_vertices("a")
        self.assertEqual(dsu.find("a"), "a")
        self.assertEqual((dsu.finds, dsu.find_steps, dsu.path_compressions), (1, 0, 0))

    def test_find_after_union(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.union("a", "b")
        self.assertEqual(dsu.find("a"), "a")
        self.assertEqual(dsu.find("b"), "a")

    def test_find_counts_every_call(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.union("a", "b")  # two finds
        self.assertEqual(dsu.finds, 2)
        dsu.find("b")  # one more
        self.assertEqual(dsu.finds, 3)
        dsu.same("a", "b")  # two more
        self.assertEqual(dsu.finds, 5)
        dsu.size_of("b")  # one more
        self.assertEqual(dsu.finds, 6)
        dsu.components()  # one per vertex
        self.assertEqual(dsu.finds, 8)

    def test_path_compression_flattens_chain(self) -> None:
        dsu = with_vertices("a", "b", "c", "d", "e", "f", "g", "h")
        dsu.union("a", "b")  # root a, size 2
        dsu.union("c", "d")  # root c, size 2
        dsu.union("a", "c")  # tie 2 = 2: a (0) stays root, c under a (d depth 2)
        dsu.union("e", "f")  # root e, size 2
        dsu.union("g", "h")  # root g, size 2
        dsu.union("e", "g")  # root e, size 4 (h depth 2)
        dsu.union("a", "e")  # tie 4 = 4: a stays root, e under a (h depth 3)
        self.assertEqual(dsu.parent, [0, 0, 0, 2, 0, 4, 4, 6])
        before_steps = dsu.find_steps
        before_compressions = dsu.path_compressions
        self.assertEqual(dsu.find("h"), "a")
        self.assertEqual(dsu.find_steps - before_steps, 3)
        self.assertEqual(dsu.path_compressions - before_compressions, 2)
        self.assertEqual(dsu.parent, [0, 0, 0, 2, 0, 4, 0, 0])
        self.assertEqual(dsu.find("h"), "a")
        self.assertEqual(dsu.find_steps - before_steps, 4)
        self.assertEqual(dsu.path_compressions - before_compressions, 2)

    def test_depth_two_compresses_one_link(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.union("a", "b")
        dsu.union("c", "d")
        dsu.union("a", "c")
        self.assertEqual(dsu.parent[3], 2)  # d -> c -> a
        self.assertEqual(dsu.find("d"), "a")
        self.assertEqual(dsu.parent[3], 0)
        self.assertEqual(dsu.parent[2], 0)

    def test_no_compression_on_single_hop(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.union("a", "b")
        steps = dsu.find_steps
        compressions = dsu.path_compressions
        dsu.find("b")
        self.assertEqual(dsu.find_steps - steps, 1)
        self.assertEqual(dsu.path_compressions, compressions)

    def test_same(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.union("a", "b")
        self.assertTrue(dsu.same("a", "b"))
        self.assertTrue(dsu.same("b", "a"))
        self.assertFalse(dsu.same("a", "c"))
        self.assertEqual(dsu.finds, 8)

    def test_size_of(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.union("a", "b")
        self.assertEqual(dsu.size_of("a"), 2)
        self.assertEqual(dsu.size_of("b"), 2)
        self.assertEqual(dsu.size_of("c"), 1)


class UnionTests(unittest.TestCase):
    def test_union_by_size_attaches_smaller_under_larger(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.union("a", "b")  # a root, size 2
        dsu.union("c", "a")  # c's set (1) joins a's set (2) even though c is first
        self.assertEqual(dsu.find("c"), "a")
        self.assertEqual(dsu.size_of("a"), 3)
        self.assertEqual(dsu.unions, 2)
        self.assertEqual(dsu.component_count, 1)

    def test_tie_break_prefers_smaller_index(self) -> None:
        dsu = with_vertices("z", "y", "b", "a")
        # indices: z=0, y=1, b=2, a=3 (insertion order, not name order)
        dsu.union("z", "y")
        dsu.union("b", "a")
        dsu.union("a", "b")  # noop
        self.assertEqual(dsu.find("y"), "z")
        self.assertEqual(dsu.find("a"), "b")
        dsu.union("a", "z")  # both sets size 2: smaller root index z (0) wins
        self.assertEqual(dsu.find("a"), "z")
        self.assertEqual(dsu.find("y"), "z")
        self.assertEqual(dsu.find("b"), "z")
        self.assertEqual(dsu.size_of("a"), 4)

    def test_tie_break_independent_of_argument_order(self) -> None:
        left = with_vertices("m", "n")
        left.union("m", "n")
        right = with_vertices("m", "n")
        right.union("n", "m")
        self.assertEqual(left.find("n"), "m")
        self.assertEqual(right.find("n"), "m")

    def test_noop_union(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.union("a", "b")
        dsu.union("b", "a")
        dsu.union("a", "a")
        self.assertEqual(dsu.unions, 1)
        self.assertEqual(dsu.noops, 2)
        self.assertEqual(dsu.component_count, 1)

    def test_union_same_vertex_existing(self) -> None:
        dsu = with_vertices("a")
        dsu.union("a", "a")
        self.assertEqual((dsu.unions, dsu.noops), (0, 1))
        self.assertEqual(dsu.component_count, 1)
        self.assertEqual(dsu.finds, 2)

    def test_union_by_size_balanced_depth(self) -> None:
        dsu = with_vertices(*[f"v{index:03d}" for index in range(64)])
        names = dsu.names
        step = 1
        while step < 64:
            for start in range(0, 64, 2 * step):
                dsu.union(names[start], names[start + step])
            step *= 2
        self.assertEqual(dsu.component_count, 1)
        deepest = 0
        for vertex in range(64):
            depth = 0
            node = vertex
            while dsu.parent[node] != node:
                node = dsu.parent[node]
                depth += 1
            deepest = max(deepest, depth)
        self.assertLessEqual(deepest, 6)
        self.assertEqual(dsu.unions, 63)
        self.assertEqual(dsu.noops, 0)

    def test_component_count_tracks_unions(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        self.assertEqual(dsu.component_count, 4)
        dsu.union("a", "b")
        self.assertEqual(dsu.component_count, 3)
        dsu.union("b", "c")
        self.assertEqual(dsu.component_count, 2)
        dsu.union("a", "c")
        self.assertEqual(dsu.component_count, 2)
        dsu.union("c", "d")
        self.assertEqual(dsu.component_count, 1)


class ComponentsTests(unittest.TestCase):
    def test_components_empty(self) -> None:
        self.assertEqual(DisjointSetUnion().components(), [])

    def test_components_sorted_members_and_groups(self) -> None:
        dsu = with_vertices("c", "a", "b", "e", "d")
        dsu.union("c", "b")
        dsu.union("a", "c")
        dsu.union("e", "d")
        self.assertEqual(
            dsu.components(),
            [["a", "b", "c"], ["d", "e"]],
        )

    def test_components_order_by_smallest_member(self) -> None:
        dsu = with_vertices("d", "b", "c", "a")
        dsu.union("d", "c")
        dsu.union("b", "a")
        self.assertEqual(dsu.components(), [["a", "b"], ["c", "d"]])

    def test_components_code_point_order(self) -> None:
        dsu = with_vertices("👋", "\ue000", "가", "A")
        dsu.union("👋", "가")
        dsu.union("\ue000", "A")
        self.assertEqual(
            dsu.components(),
            [["A", "\ue000"], ["가", "👋"]],
        )

    def test_components_compresses_paths(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.union("a", "b")
        dsu.union("c", "d")
        dsu.union("a", "c")
        self.assertEqual(dsu.parent[3], 2)
        dsu.components()
        self.assertEqual(dsu.parent[3], 0)
        self.assertEqual(dsu.parent[2], 0)


class EdgeTests(unittest.TestCase):
    def test_edge_recorded_normalised(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.add_edge("b", "a", 5)
        self.assertEqual(dsu.edge_count, 1)
        edge = dsu.edges[0]
        self.assertEqual((dsu.names[edge.u], dsu.names[edge.v], edge.weight), ("a", "b", 5))

    def test_edge_code_point_normalisation(self) -> None:
        dsu = with_vertices("👋", "\ue000", "가")
        dsu.add_edge("👋", "가", 1)
        edge = dsu.edges[0]
        self.assertEqual((dsu.names[edge.u], dsu.names[edge.v]), ("가", "👋"))
        dsu.add_edge("\ue000", "👋", 2)
        edge = dsu.edges[1]
        self.assertEqual((dsu.names[edge.u], dsu.names[edge.v]), ("\ue000", "👋"))

    def test_self_loop_rejected(self) -> None:
        dsu = with_vertices("a")
        with self.assertRaises(DsuError) as caught:
            dsu.add_edge("a", "a", 3)
        self.assertEqual(str(caught.exception), "self-loop on 'a' is not allowed.")
        self.assertEqual(dsu.edge_count, 0)

    def test_self_loop_on_missing_vertex_reports_missing(self) -> None:
        dsu = with_vertices("a")
        with self.assertRaises(DsuError) as caught:
            dsu.add_edge("z", "z", 3)
        self.assertEqual(str(caught.exception), "vertex 'z' does not exist.")

    def test_parallel_edges_are_kept(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.add_edge("a", "b", 4)
        dsu.add_edge("b", "a", 2)
        self.assertEqual(dsu.edge_count, 2)
        line = dsu.mst()
        self.assertEqual(line, "[a-b(2)] = 2")
        self.assertEqual((dsu.edges_examined, dsu.edges_accepted), (2, 1))

    def test_zero_weight_edge(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.add_edge("a", "b", 0)
        self.assertEqual(dsu.mst(), "[a-b(0)] = 0")
        self.assertEqual(dsu.last_mst_weight, 0)


class MstTests(unittest.TestCase):
    def test_mst_empty_graph(self) -> None:
        dsu = DisjointSetUnion()
        self.assertEqual(dsu.mst(), "[] = 0")
        self.assertEqual(dsu.last_mst_weight, 0)
        self.assertEqual((dsu.mst_runs, dsu.sorts, dsu.comparisons), (1, 1, 0))

    def test_mst_single_vertex(self) -> None:
        dsu = with_vertices("a")
        self.assertEqual(dsu.mst(), "[] = 0")
        self.assertEqual((dsu.edges_examined, dsu.edges_accepted), (0, 0))

    def test_mst_two_vertices_without_edges_is_disconnected(self) -> None:
        dsu = with_vertices("a", "b")
        self.assertEqual(dsu.mst(), "[] = 0 (disconnected: 2 components)")

    def test_mst_triangle(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", 1)
        dsu.add_edge("b", "c", 2)
        dsu.add_edge("a", "c", 3)
        self.assertEqual(dsu.mst(), "[a-b(1), b-c(2)] = 3")
        self.assertEqual(dsu.last_mst_weight, 3)
        self.assertEqual((dsu.edges_examined, dsu.edges_accepted), (3, 2))
        self.assertEqual(dsu.mst_runs, 1)
        self.assertEqual(dsu.sorts, 1)

    def test_mst_orders_by_weight_then_endpoints(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("b", "c", 1)
        dsu.add_edge("a", "c", 1)
        dsu.add_edge("a", "b", 1)
        self.assertEqual(dsu.mst(), "[a-b(1), a-c(1)] = 2")
        self.assertEqual((dsu.edges_examined, dsu.edges_accepted), (3, 2))

    def test_mst_does_not_mutate_interactive_dsu(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.union("a", "b")
        dsu.add_edge("a", "c", 4)
        dsu.add_edge("b", "c", 1)
        parents = list(dsu.parent)
        sizes = list(dsu.sizes)
        counters = (dsu.finds, dsu.find_steps, dsu.path_compressions, dsu.unions, dsu.noops)
        self.assertEqual(dsu.mst(), "[b-c(1), a-c(4)] = 5")
        self.assertEqual(dsu.parent, parents)
        self.assertEqual(dsu.sizes, sizes)
        self.assertEqual(
            (dsu.finds, dsu.find_steps, dsu.path_compressions, dsu.unions, dsu.noops),
            counters,
        )
        # The interactive DSU still thinks a and b are joined and c is alone.
        self.assertTrue(dsu.same("a", "b"))
        self.assertFalse(dsu.same("a", "c"))
        self.assertEqual(dsu.component_count, 2)

    def test_mst_disconnected_forest(self) -> None:
        dsu = with_vertices("a", "b", "c", "d", "e")
        dsu.add_edge("a", "b", 1)
        dsu.add_edge("c", "d", 2)
        dsu.add_edge("d", "e", 3)
        self.assertEqual(
            dsu.mst(),
            "[a-b(1), c-d(2), d-e(3)] = 6 (disconnected: 2 components)",
        )
        self.assertEqual(dsu.last_mst_weight, 6)

    def test_mst_cycle_edges_skipped(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.add_edge("a", "b", 1)
        dsu.add_edge("b", "c", 2)
        dsu.add_edge("c", "d", 3)
        dsu.add_edge("d", "a", 4)
        dsu.add_edge("a", "c", 5)
        self.assertEqual(dsu.mst(), "[a-b(1), b-c(2), c-d(3)] = 6")
        self.assertEqual((dsu.edges_examined, dsu.edges_accepted), (5, 3))

    def test_mst_multiple_runs_accumulate_counters(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", 3)
        dsu.mst()
        comparisons_after_first = dsu.comparisons
        dsu.add_edge("b", "c", 1)
        self.assertEqual(dsu.mst(), "[b-c(1), a-b(3)] = 4")
        self.assertEqual(dsu.mst_runs, 2)
        self.assertEqual(dsu.sorts, 2)
        self.assertEqual(dsu.edges_examined, 1 + 2)
        self.assertEqual(dsu.edges_accepted, 1 + 2)
        self.assertGreater(dsu.comparisons, comparisons_after_first)
        self.assertEqual(dsu.last_mst_weight, 4)

    def test_mst_last_weight_updated_after_disconnected(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", 7)
        self.assertEqual(dsu.mst(), "[a-b(7)] = 7 (disconnected: 2 components)")
        self.assertEqual(dsu.last_mst_weight, 7)

    def test_mst_max_weight_single_edge(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.add_edge("a", "b", MAX_WEIGHT)
        self.assertEqual(dsu.mst(), f"[a-b({MAX_WEIGHT})] = {MAX_WEIGHT}")
        self.assertEqual(dsu.last_mst_weight, MAX_WEIGHT)

    def test_mst_overflow_exact_boundary(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", MAX_WEIGHT - 1)
        dsu.add_edge("b", "c", 1)
        self.assertEqual(dsu.mst(), f"[b-c(1), a-b({MAX_WEIGHT - 1})] = {MAX_WEIGHT}")
        self.assertEqual(dsu.last_mst_weight, MAX_WEIGHT)

    def test_mst_overflow_raises(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", MAX_WEIGHT)
        dsu.add_edge("b", "c", 1)
        with self.assertRaises(DsuError) as caught:
            dsu.mst()
        self.assertEqual(str(caught.exception), "total weight overflow on edge 'a-b'.")

    def test_mst_overflow_skipped_cycle_edge_does_not_raise(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", 1)
        dsu.add_edge("b", "c", 1)
        dsu.add_edge("a", "c", MAX_WEIGHT)  # closes a cycle, never accepted
        self.assertEqual(dsu.mst(), "[a-b(1), b-c(1)] = 2")

    def test_mst_overflow_uses_code_point_edge_name(self) -> None:
        dsu = with_vertices("가", "나", "다")
        dsu.add_edge("가", "나", MAX_WEIGHT)
        dsu.add_edge("나", "다", 1)  # lighter edge accepted first
        with self.assertRaises(DsuError) as caught:
            dsu.mst()
        self.assertEqual(str(caught.exception), "total weight overflow on edge '가-나'.")

    def test_mst_isolated_vertices_count_as_components(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.add_edge("b", "c", 5)
        self.assertEqual(dsu.mst(), "[b-c(5)] = 5 (disconnected: 3 components)")

    def test_mst_unicode_edge_names(self) -> None:
        dsu = with_vertices("가", "👋", "\ue000")
        dsu.add_edge("👋", "가", 2)
        dsu.add_edge("\ue000", "👋", 1)
        self.assertEqual(dsu.mst(), "[\ue000-👋(1), 가-👋(2)] = 3")

    def test_mst_large_zero_weight_graph(self) -> None:
        dsu = with_vertices(*[f"n{index:02d}" for index in range(30)])
        names = dsu.names
        for index in range(1, 30):
            dsu.add_edge(names[index - 1], names[index], 0)
        line = dsu.mst()
        self.assertTrue(line.endswith("] = 0"))
        self.assertEqual(dsu.edges_accepted, 29)


class SortTests(unittest.TestCase):
    def test_sort_empty_and_single(self) -> None:
        dsu = with_vertices("a", "b")
        self.assertEqual(dsu._merge_sort([]), [])
        self.assertEqual(dsu.comparisons, 0)
        dsu.add_edge("a", "b", 1)
        ordered = dsu._merge_sort(dsu.edges)
        self.assertEqual(len(ordered), 1)
        self.assertEqual(dsu.comparisons, 0)

    def test_sort_stable_for_parallel_edges(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("a", "b", 1)
        first = dsu.edges[0]
        dsu.add_edge("b", "a", 1)
        second = dsu.edges[1]
        ordered = dsu._merge_sort(dsu.edges)
        self.assertIs(ordered[0], first)
        self.assertIs(ordered[1], second)
        self.assertEqual(dsu.comparisons, 1)

    def test_sort_orders_weight_first(self) -> None:
        dsu = with_vertices("a", "b", "c")
        dsu.add_edge("b", "c", 3)
        dsu.add_edge("a", "b", 1)
        dsu.add_edge("a", "c", 2)
        ordered = dsu._merge_sort(dsu.edges)
        self.assertEqual([edge.weight for edge in ordered], [1, 2, 3])
        # width 1: merge (3,1) -> 1 comparison, run [2] alone; width 2: merging [1,3] with [2] -> 2
        self.assertEqual(dsu.comparisons, 3)

    def test_sort_orders_endpoints_for_equal_weights(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.add_edge("c", "d", 1)
        dsu.add_edge("b", "c", 1)
        dsu.add_edge("a", "d", 1)
        dsu.add_edge("a", "b", 1)
        dsu.add_edge("a", "c", 1)
        ordered = dsu._merge_sort(dsu.edges)
        pairs = [(dsu.names[edge.u], dsu.names[edge.v]) for edge in ordered]
        self.assertEqual(
            pairs,
            [("a", "b"), ("a", "c"), ("a", "d"), ("b", "c"), ("c", "d")],
        )

    def test_sort_comparisons_for_reverse_input(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.add_edge("a", "b", 4)
        dsu.add_edge("a", "b", 3)
        dsu.add_edge("a", "b", 2)
        dsu.add_edge("a", "b", 1)
        dsu._merge_sort(dsu.edges)
        # width 1: (4,3) -> 1, (2,1) -> 1; width 2: merge [3,4] and [1,2] -> 2
        self.assertEqual(dsu.comparisons, 4)

    def test_sort_comparisons_for_sorted_input(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        for weight in (1, 2, 3, 4):
            dsu.add_edge("a", "b", weight)
        dsu._merge_sort(dsu.edges)
        # width 1: 2 comparisons; width 2: merging [1,2] with [3,4] takes 2
        self.assertEqual(dsu.comparisons, 4)

    def test_sort_comparisons_odd_count(self) -> None:
        dsu = with_vertices("a", "b")
        for weight in (3, 1, 2):
            dsu.add_edge("a", "b", weight)
        ordered = dsu._merge_sort(dsu.edges)
        self.assertEqual([edge.weight for edge in ordered], [1, 2, 3])
        # width 1: merge (3,1) -> 1 comparison; run 2 alone. width 2: merge [1,3] and [2]
        self.assertEqual(dsu.comparisons, 3)

    def test_sort_does_not_modify_original_list(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.add_edge("a", "b", 2)
        dsu.add_edge("a", "b", 1)
        original = list(dsu.edges)
        ordered = dsu._merge_sort(dsu.edges)
        self.assertIsNot(ordered, dsu.edges)
        self.assertIs(dsu.edges[0], original[0])
        self.assertEqual([edge.weight for edge in ordered], [1, 2])


class DumpTests(unittest.TestCase):
    def test_dump_empty(self) -> None:
        self.assertEqual(DisjointSetUnion().dump_lines(), [])

    def test_dump_shows_parent_size_and_root(self) -> None:
        dsu = with_vertices("a", "b", "c", "d", "e", "f", "g", "h")
        dsu.union("a", "b")
        dsu.union("c", "d")
        dsu.union("a", "c")
        dsu.union("e", "f")
        dsu.union("g", "h")
        dsu.union("e", "g")
        dsu.union("a", "e")
        self.assertEqual(
            dsu.dump_lines(),
            [
                "a: parent=a, size=8, root=a",
                "b: parent=a, size=8, root=a",
                "c: parent=a, size=8, root=a",
                "d: parent=c, size=8, root=a",
                "e: parent=a, size=8, root=a",
                "f: parent=e, size=8, root=a",
                "g: parent=e, size=8, root=a",
                "h: parent=g, size=8, root=a",
            ],
        )

    def test_dump_is_read_only(self) -> None:
        dsu = with_vertices("a", "b", "c", "d")
        dsu.union("a", "b")
        dsu.union("c", "d")
        dsu.union("a", "c")
        parents = list(dsu.parent)
        counters = (
            dsu.finds, dsu.find_steps, dsu.path_compressions, dsu.unions, dsu.noops
        )
        dsu.dump_lines()
        self.assertEqual(dsu.parent, parents)
        self.assertEqual(
            (dsu.finds, dsu.find_steps, dsu.path_compressions, dsu.unions, dsu.noops),
            counters,
        )

    def test_dump_keeps_insertion_order(self) -> None:
        dsu = with_vertices("z", "a")
        self.assertEqual(
            dsu.dump_lines(),
            ["z: parent=z, size=1, root=z", "a: parent=a, size=1, root=a"],
        )


class ClearTests(unittest.TestCase):
    def test_clear_resets_state_and_keeps_counters(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.union("a", "b")
        dsu.add_edge("a", "b", 2)
        dsu.mst()
        counters = (
            dsu.adds,
            dsu.unions,
            dsu.noops,
            dsu.finds,
            dsu.find_steps,
            dsu.path_compressions,
            dsu.mst_runs,
            dsu.sorts,
            dsu.comparisons,
            dsu.edges_examined,
            dsu.edges_accepted,
        )
        dsu.clear()
        self.assertEqual(dsu.vertex_count, 0)
        self.assertEqual(dsu.edge_count, 0)
        self.assertEqual(dsu.component_count, 0)
        self.assertIsNone(dsu.last_mst_weight)
        self.assertEqual(dsu.parent, [])
        self.assertEqual(dsu.sizes, [])
        self.assertEqual(dsu.names, [])
        self.assertEqual(
            (
                dsu.adds,
                dsu.unions,
                dsu.noops,
                dsu.finds,
                dsu.find_steps,
                dsu.path_compressions,
                dsu.mst_runs,
                dsu.sorts,
                dsu.comparisons,
                dsu.edges_examined,
                dsu.edges_accepted,
            ),
            counters,
        )

    def test_clear_allows_reuse(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.union("a", "b")
        dsu.clear()
        dsu.add("a")
        dsu.add("b")
        self.assertEqual(dsu.component_count, 2)
        self.assertFalse(dsu.same("a", "b"))
        self.assertEqual(dsu.size_of("a"), 1)

    def test_mst_after_clear_reports_none_weight(self) -> None:
        dsu = with_vertices("a", "b")
        dsu.add_edge("a", "b", 3)
        dsu.mst()
        dsu.clear()
        self.assertIsNone(dsu.last_mst_weight)
        with self.assertRaises(DsuError) as caught:
            dsu.find("a")
        self.assertEqual(str(caught.exception), "vertex 'a' does not exist.")


class RandomGraphTests(unittest.TestCase):
    def test_random_graphs_match_reference(self) -> None:
        generator = random.Random(20261226)
        for trial in range(40):
            name_count = generator.randint(1, 14)
            names = [f"v{index:02d}" for index in range(name_count)]
            dsu = with_vertices(*names)
            edge_count = generator.randint(0, name_count * 3)
            edges = []
            for _ in range(edge_count):
                left = generator.randrange(name_count)
                right = generator.randrange(name_count)
                if left == right:
                    continue
                weight = generator.choice([0, 1, 2, 3, 5, 8, 13, 1000])
                edges.append((names[left], names[right], weight))
                dsu.add_edge(names[left], names[right], weight)
            expected_total, expected_edges = reference_mst(names, edges)
            line = dsu.mst()
            self.assertTrue(line.startswith("["), line)
            self.assertEqual(dsu.last_mst_weight, expected_total)
            self.assertEqual(dsu.edges_accepted, len(expected_edges))
            self.assertEqual(dsu.edges_examined, len(edges))
            accepted_part = line[1 : line.index("]")]
            if accepted_part:
                parts = accepted_part.split(", ")
                self.assertEqual(len(parts), len(expected_edges))
                for part, (left, right, weight) in zip(parts, expected_edges):
                    low, high = sorted((left, right))
                    self.assertEqual(part, f"{low}-{high}({weight})")
            elif name_count >= 2:
                self.assertIn("disconnected", line)

    def test_random_union_operations_keep_invariants(self) -> None:
        generator = random.Random(1414)
        names = [f"k{index}" for index in range(24)]
        dsu = with_vertices(*names)
        for _ in range(200):
            left = generator.choice(names)
            right = generator.choice(names)
            dsu.union(left, right)
            # Every find returns a root whose parent is itself, and every
            # vertex in a set reports the same root and size.
            root_left = dsu.find(left)
            root_right = dsu.find(right)
            self.assertEqual(root_left, root_right)
            root_index = dsu.names.index(root_left)
            self.assertEqual(dsu.parent[root_index], root_index)
            self.assertEqual(dsu.size_of(left), dsu.size_of(right))
            members = [
                vertex
                for vertex in range(dsu.vertex_count)
                if dsu.find(dsu.names[vertex]) == root_left
            ]
            self.assertEqual(dsu.size_of(left), len(members))
        self.assertEqual(dsu.vertex_count, len(names))
        self.assertEqual(dsu.adds, len(names))
        self.assertEqual(dsu.unions + dsu.noops, 200)
        self.assertEqual(dsu.component_count, len(dsu.components()))
        members_by_root = {}
        for name in names:
            root = dsu.find(name)
            members_by_root[root] = members_by_root.get(root, 0) + 1
        self.assertEqual(len(members_by_root), dsu.component_count)
        for root, count in members_by_root.items():
            self.assertEqual(dsu.size_of(root), count)


if __name__ == "__main__":
    unittest.main()
