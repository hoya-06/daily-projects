"""Tests for the DAG, the binary min-heap, Kahn's algorithm and the DP passes."""

from __future__ import annotations

import unittest

from dagops.errors import DagError
from dagops.graph import MAX_WEIGHT, DagGraph, MinHeap


def build(vertices, edges) -> DagGraph:
    graph = DagGraph()
    for name in vertices:
        graph.add_vertex(name)
    for from_name, to_name, weight in edges:
        graph.add_edge(from_name, to_name, weight)
    return graph


class MinHeapTests(unittest.TestCase):
    def test_starts_empty(self) -> None:
        heap = MinHeap()
        self.assertTrue(heap.is_empty())
        self.assertEqual(len(heap), 0)
        self.assertEqual((heap.pushes, heap.pops, heap.comparisons), (0, 0, 0))

    def test_push_and_pop_order(self) -> None:
        heap = MinHeap()
        for value in (5, 1, 3, 0, 9, 2):
            heap.push(value)
        popped = []
        while not heap.is_empty():
            popped.append(heap.pop())
        self.assertEqual(popped, [0, 1, 2, 3, 5, 9])
        self.assertEqual(heap.pushes, 6)
        self.assertEqual(heap.pops, 6)

    def test_comparison_counts(self) -> None:
        heap = MinHeap()
        heap.push(3)
        self.assertEqual((heap.comparisons, heap.pushes), (0, 1))
        heap.push(1)  # sift-up: 1 < 3, one comparison, swap
        self.assertEqual(heap.comparisons, 1)
        heap.push(2)  # 2 < 1 is false: one comparison, no swap
        self.assertEqual(heap.comparisons, 2)
        self.assertEqual(heap.items, [1, 3, 2])
        self.assertEqual(heap.pop(), 1)  # right child absent: 1 comparison (3 < 2 false)
        self.assertEqual(heap.comparisons, 3)
        self.assertEqual(heap.pop(), 2)  # single child? none: 0 comparisons
        self.assertEqual(heap.comparisons, 3)
        self.assertEqual(heap.pop(), 3)  # last element: 0 comparisons
        self.assertEqual(heap.comparisons, 3)
        self.assertEqual(heap.pops, 3)

    def test_pop_picks_right_child_when_smaller(self) -> None:
        heap = MinHeap()
        for value in (0, 5, 2):
            heap.push(value)
        # items: [0, 5, 2]; pop 0 -> [2, 5]; left 5, right absent -> stays (2 < 5)
        self.assertEqual(heap.pop(), 0)
        self.assertEqual(heap.items, [2, 5])
        # pop 2 -> [5]
        self.assertEqual(heap.pop(), 2)
        self.assertEqual(heap.items, [5])

    def test_sift_down_chooses_smallest_child(self) -> None:
        heap = MinHeap()
        for value in (0, 7, 3, 9, 8):
            heap.push(value)
        # items [0, 7, 3, 9, 8]; pop 0 -> last 8 at root: children 7 and 3
        # right (3) < left (7) -> best = right; 3 < 8 -> swap
        self.assertEqual(heap.pop(), 0)
        self.assertEqual(heap.items[0], 3)
        self.assertEqual(heap.pop(), 3)
        self.assertEqual(heap.pop(), 7)
        self.assertEqual(heap.pop(), 8)
        self.assertEqual(heap.pop(), 9)


class VertexAndEdgeTests(unittest.TestCase):
    def test_add_vertex_keeps_code_point_order(self) -> None:
        graph = build(["z", "a", "m"], [])
        self.assertEqual([v.name for v in graph.vertices], ["a", "m", "z"])
        self.assertEqual(graph.query_vertices(), 3)
        self.assertFalse(graph.query_empty())
        self.assertEqual(graph.adds, 3)

    def test_duplicate_vertex(self) -> None:
        graph = build(["a"], [])
        with self.assertRaises(DagError) as caught:
            graph.add_vertex("a")
        self.assertEqual(str(caught.exception), "vertex 'a' already exists.")

    def test_add_edge_requires_existing_endpoints(self) -> None:
        graph = build(["a"], [])
        with self.assertRaises(DagError) as caught:
            graph.add_edge("x", "y", 1)
        self.assertEqual(str(caught.exception), "vertex 'x' does not exist.")
        with self.assertRaises(DagError) as caught:
            graph.add_edge("a", "y", 1)
        self.assertEqual(str(caught.exception), "vertex 'y' does not exist.")
        # The first endpoint is checked first even when both are missing.
        with self.assertRaises(DagError) as caught:
            graph.add_edge("b", "a", 1)
        self.assertEqual(str(caught.exception), "vertex 'b' does not exist.")

    def test_self_loop_rejected_after_existence(self) -> None:
        graph = build(["a"], [])
        with self.assertRaises(DagError) as caught:
            graph.add_edge("a", "a", 1)
        self.assertEqual(str(caught.exception), "self-loop on 'a' is not allowed.")
        with self.assertRaises(DagError) as caught:
            graph.add_edge("q", "q", 1)
        self.assertEqual(str(caught.exception), "vertex 'q' does not exist.")

    def test_parallel_edges_kept_in_insertion_order(self) -> None:
        graph = build(["a", "b"], [("a", "b", 5), ("a", "b", 2), ("a", "b", 0)])
        self.assertEqual(graph.query_edges(), 3)
        self.assertEqual(graph.adds, 5)
        self.assertEqual(graph.dump_lines(), ["a: [b(5), b(2), b(0)]", "b: []"])

    def test_dump_and_queries(self) -> None:
        graph = build(["b", "a", "c"], [("a", "c", 3), ("b", "c", 0)])
        self.assertEqual(graph.query_edges(), 2)
        self.assertEqual(
            graph.dump_lines(),
            ["a: [c(3)]", "b: [c(0)]", "c: []"],
        )

    def test_empty_graph_queries(self) -> None:
        graph = DagGraph()
        self.assertEqual(graph.query_vertices(), 0)
        self.assertEqual(graph.query_edges(), 0)
        self.assertTrue(graph.query_empty())
        self.assertEqual(graph.dump_lines(), [])

    def test_unicode_code_point_order(self) -> None:
        # U+E000 is below the emoji U+1F44B by code point (but above it in UTF-16).
        graph = build(["\U0001f44b", "\ue000", "a"], [])
        self.assertEqual([v.name for v in graph.vertices], ["a", "\ue000", "\U0001f44b"])

    def test_nul_in_vertex_name(self) -> None:
        graph = build(["a\x00b"], [])
        self.assertEqual(graph.dump_lines(), ["a\x00b: []"])
        with self.assertRaises(DagError) as caught:
            graph.add_vertex("a\x00b")
        self.assertEqual(str(caught.exception), "vertex 'a\x00b' already exists.")


class ToposortTests(unittest.TestCase):
    def test_empty_graph(self) -> None:
        graph = DagGraph()
        self.assertEqual(graph.toposort(), "[]")
        self.assertEqual(graph.last_order, [])
        self.assertEqual(graph.topo_runs, 1)
        self.assertEqual((graph.heap_pushes, graph.heap_pops, graph.comparisons), (0, 0, 0))

    def test_single_vertex(self) -> None:
        graph = build(["a"], [])
        self.assertEqual(graph.toposort(), "[a]")
        self.assertEqual(graph.heap_pushes, 1)
        self.assertEqual(graph.heap_pops, 1)
        self.assertEqual(graph.comparisons, 0)

    def test_chain_added_backwards(self) -> None:
        graph = build(["d", "c", "b", "a"], [("c", "d", 1), ("b", "c", 1), ("a", "b", 1)])
        self.assertEqual(graph.toposort(), "[a, b, c, d]")

    def test_diamond_picks_smallest_ready(self) -> None:
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 1), ("a", "c", 1), ("b", "d", 1), ("c", "d", 1)],
        )
        self.assertEqual(graph.toposort(), "[a, b, c, d]")

    def test_ready_tie_break_is_code_point_order(self) -> None:
        # Added in reverse: insertion order must not matter.
        graph = build(["z", "m", "a"], [])
        self.assertEqual(graph.toposort(), "[a, m, z]")
        graph = build(["\U0001f44b", "\ue000"], [])
        self.assertEqual(graph.toposort(), "[\ue000, \U0001f44b]")

    def test_heap_popping_smallest_among_many_ready(self) -> None:
        # a unlocks d and f; b unlocks c and e; ready set grows as vertices are emitted.
        graph = build(
            ["a", "b", "c", "d", "e", "f"],
            [("a", "f", 1), ("a", "d", 1), ("b", "e", 1), ("b", "c", 1)],
        )
        self.assertEqual(graph.toposort(), "[a, b, c, d, e, f]")

    def test_parallel_edges_count_in_in_degree(self) -> None:
        graph = build(["a", "b", "c"], [("a", "b", 1), ("a", "b", 2), ("b", "c", 3)])
        self.assertEqual(graph.toposort(), "[a, b, c]")

    def test_disconnected_components(self) -> None:
        graph = build(["a", "b", "c", "d"], [("b", "d", 1)])
        self.assertEqual(graph.toposort(), "[a, b, c, d]")

    def test_two_vertex_cycle(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1), ("b", "a", 1)])
        with self.assertRaises(DagError) as caught:
            graph.toposort()
        self.assertEqual(str(caught.exception), "cycle detected: [a, b].")
        self.assertEqual(graph.topo_runs, 1)

    def test_cycle_with_tail_and_downstream(self) -> None:
        # a -> b, b -> c, c -> b (cycle), c -> d (blocked downstream vertex).
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 1), ("b", "c", 1), ("c", "b", 1), ("c", "d", 1)],
        )
        with self.assertRaises(DagError) as caught:
            graph.toposort()
        self.assertEqual(str(caught.exception), "cycle detected: [b, c, d].")

    def test_self_loop_impossible_but_long_cycle(self) -> None:
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 1), ("b", "c", 1), ("c", "d", 1), ("d", "a", 1)],
        )
        with self.assertRaises(DagError) as caught:
            graph.toposort()
        self.assertEqual(str(caught.exception), "cycle detected: [a, b, c, d].")

    def test_cycle_does_not_replace_last_order(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1)])
        self.assertEqual(graph.toposort(), "[a, b]")
        graph.add_edge("b", "a", 1)
        with self.assertRaises(DagError):
            graph.toposort()
        self.assertEqual(graph.last_order, ["a", "b"])

    def test_counts_pushes_pops_comparisons_and_edges(self) -> None:
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 1), ("a", "c", 1), ("b", "d", 1), ("c", "d", 1)],
        )
        graph.toposort()
        self.assertEqual(graph.heap_pushes, 4)
        self.assertEqual(graph.heap_pops, 4)
        self.assertEqual(graph.comparisons, 1)
        self.assertEqual(graph.edges_examined, 8)

    def test_topo_only_does_not_touch_duration_or_critical_path(self) -> None:
        graph = build(["a", "b"], [("a", "b", 3)])
        graph.toposort()
        self.assertIsNone(graph.last_duration)
        self.assertIsNone(graph.last_critical_path)
        self.assertEqual(graph.last_order, ["a", "b"])


class ScheduleTests(unittest.TestCase):
    def test_empty_graph(self) -> None:
        graph = DagGraph()
        self.assertEqual(graph.schedule(), [])
        self.assertEqual(graph.last_duration, 0)
        self.assertEqual(graph.last_order, [])
        self.assertEqual(graph.schedule_runs, 1)

    def test_single_vertex(self) -> None:
        graph = build(["a"], [])
        self.assertEqual(graph.schedule(), ["a: earliest=0, latest=0, slack=0"])
        self.assertEqual(graph.last_duration, 0)

    def test_project_diamond(self) -> None:
        graph = build(
            ["plan", "design", "backend", "frontend", "test"],
            [
                ("plan", "design", 3),
                ("design", "backend", 5),
                ("design", "frontend", 4),
                ("backend", "test", 4),
                ("frontend", "test", 3),
            ],
        )
        self.assertEqual(
            graph.schedule(),
            [
                "plan: earliest=0, latest=0, slack=0",
                "design: earliest=3, latest=3, slack=0",
                "backend: earliest=8, latest=8, slack=0",
                "frontend: earliest=7, latest=9, slack=2",
                "test: earliest=12, latest=12, slack=0",
            ],
        )
        self.assertEqual(graph.last_duration, 12)

    def test_disconnected_components_share_project_duration(self) -> None:
        graph = build(["a", "b", "c", "d"], [("a", "b", 5), ("c", "d", 2)])
        self.assertEqual(
            graph.schedule(),
            [
                "a: earliest=0, latest=0, slack=0",
                "b: earliest=5, latest=5, slack=0",
                "c: earliest=0, latest=3, slack=3",
                "d: earliest=2, latest=5, slack=3",
            ],
        )
        self.assertEqual(graph.last_duration, 5)

    def test_zero_weights(self) -> None:
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 0), ("a", "c", 0), ("b", "d", 0), ("c", "d", 0)],
        )
        self.assertEqual(
            graph.schedule(),
            [
                "a: earliest=0, latest=0, slack=0",
                "b: earliest=0, latest=0, slack=0",
                "c: earliest=0, latest=0, slack=0",
                "d: earliest=0, latest=0, slack=0",
            ],
        )
        self.assertEqual(graph.last_duration, 0)

    def test_parallel_edge_maximum_drives_earliest(self) -> None:
        graph = build(["a", "b"], [("a", "b", 3), ("a", "b", 7), ("a", "b", 5)])
        self.assertEqual(
            graph.schedule(),
            ["a: earliest=0, latest=0, slack=0", "b: earliest=7, latest=7, slack=0"],
        )
        self.assertEqual(graph.last_duration, 7)

    def test_cycle_is_an_error(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1), ("b", "a", 1)])
        with self.assertRaises(DagError) as caught:
            graph.schedule()
        self.assertEqual(str(caught.exception), "cycle detected: [a, b].")
        self.assertEqual(graph.schedule_runs, 1)
        self.assertIsNone(graph.last_duration)

    def test_maximum_weight_boundary_is_fine(self) -> None:
        graph = build(["a", "b"], [("a", "b", MAX_WEIGHT)])
        self.assertEqual(
            graph.schedule(),
            [
                "a: earliest=0, latest=0, slack=0",
                f"b: earliest={MAX_WEIGHT}, latest={MAX_WEIGHT}, slack=0",
            ],
        )
        self.assertEqual(graph.last_duration, MAX_WEIGHT)

    def test_overflow_is_reported_with_edge(self) -> None:
        graph = build(["a", "b", "c"], [("a", "b", MAX_WEIGHT), ("b", "c", 1)])
        self.assertEqual(graph.toposort(), "[a, b, c]")  # topological sort needs no sums
        with self.assertRaises(DagError) as caught:
            graph.schedule()
        self.assertEqual(
            str(caught.exception), "earliest time overflow on edge 'b' -> 'c'."
        )
        self.assertEqual(graph.last_duration, None)

    def test_zero_plus_maximum_is_fine(self) -> None:
        graph = build(["a", "b", "c"], [("a", "b", 0), ("b", "c", MAX_WEIGHT)])
        graph.schedule()
        self.assertEqual(graph.last_duration, MAX_WEIGHT)

    def test_kahn_runs_inside_schedule_do_not_count_topo_runs(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1)])
        graph.schedule()
        self.assertEqual((graph.topo_runs, graph.schedule_runs, graph.critical_runs), (0, 1, 0))
        self.assertEqual(graph.heap_pushes, 2)
        self.assertEqual(graph.heap_pops, 2)

    def test_edges_examined_counts_all_passes(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1)])
        graph.schedule()
        # in-degree scan 1 + Kahn loop 1 + forward pass 1 + backward pass 1
        self.assertEqual(graph.edges_examined, 4)


class CriticalPathTests(unittest.TestCase):
    def test_empty_graph(self) -> None:
        graph = DagGraph()
        self.assertEqual(graph.critical_path(), "[] = 0")
        self.assertEqual(graph.last_duration, 0)
        self.assertEqual(graph.last_critical_path, [])
        self.assertEqual(graph.critical_runs, 1)

    def test_single_vertex(self) -> None:
        graph = build(["a"], [])
        self.assertEqual(graph.critical_path(), "[a] = 0")
        self.assertEqual(graph.last_critical_path, ["a"])

    def test_chain(self) -> None:
        graph = build(["a", "b", "c"], [("a", "b", 2), ("b", "c", 3)])
        self.assertEqual(graph.critical_path(), "[a, b, c] = 5")
        self.assertEqual(graph.last_duration, 5)
        self.assertEqual(graph.last_critical_path, ["a", "b", "c"])

    def test_lexicographic_tie_break(self) -> None:
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 2), ("a", "c", 2), ("b", "d", 2), ("c", "d", 2)],
        )
        self.assertEqual(graph.critical_path(), "[a, b, d] = 4")

    def test_lexicographic_tie_break_by_name_not_insertion(self) -> None:
        graph = build(["z", "y", "b", "a"], [("b", "y", 5), ("a", "z", 5)])
        self.assertEqual(graph.critical_path(), "[a, z] = 5")

    def test_disconnected_component_is_not_on_critical_path(self) -> None:
        graph = build(["a", "b", "c", "d"], [("a", "b", 5), ("c", "d", 2)])
        self.assertEqual(graph.critical_path(), "[a, b] = 5")

    def test_all_zero_weights_prefers_longer_path(self) -> None:
        # [a, b, c] and [a, c] both weigh 0; the greedy picks the smaller second name.
        graph = build(["a", "b", "c"], [("a", "b", 0), ("b", "c", 0), ("a", "c", 0)])
        self.assertEqual(graph.critical_path(), "[a, b, c] = 0")

    def test_zero_weight_detour_tie_break(self) -> None:
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 0), ("a", "c", 0), ("b", "d", 5), ("c", "d", 5)],
        )
        self.assertEqual(graph.critical_path(), "[a, b, d] = 5")

    def test_non_critical_shortcut_is_skipped(self) -> None:
        # a -> b -> d is 7; a -> d is 1 (slack on that edge's path), c -> d is short.
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 3), ("b", "d", 4), ("a", "c", 1), ("c", "d", 1)],
        )
        self.assertEqual(graph.critical_path(), "[a, b, d] = 7")

    def test_critical_successor_choice_skips_smaller_non_critical(self) -> None:
        # b is smaller than c but follows a non-critical branch; c is critical.
        graph = build(
            ["a", "b", "c", "d"],
            [("a", "b", 1), ("b", "d", 1), ("a", "c", 3), ("c", "d", 3)],
        )
        self.assertEqual(graph.critical_path(), "[a, c, d] = 6")

    def test_critical_path_with_unicode_names(self) -> None:
        graph = build(
            ["가", "나", "다"],
            [("가", "나", 2), ("나", "다", 2), ("가", "다", 4)],
        )
        self.assertEqual(graph.critical_path(), "[가, 나, 다] = 4")

    def test_overflow_in_critical_path(self) -> None:
        graph = build(["a", "b", "c"], [("a", "b", MAX_WEIGHT), ("b", "c", 1)])
        with self.assertRaises(DagError) as caught:
            graph.critical_path()
        self.assertEqual(
            str(caught.exception), "earliest time overflow on edge 'b' -> 'c'."
        )
        self.assertEqual(graph.critical_runs, 1)
        self.assertIsNone(graph.last_critical_path)

    def test_cycle_is_an_error(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1), ("b", "a", 0)])
        with self.assertRaises(DagError) as caught:
            graph.critical_path()
        self.assertEqual(str(caught.exception), "cycle detected: [a, b].")

    def test_critical_path_does_not_count_topo_runs(self) -> None:
        graph = build(["a", "b"], [("a", "b", 1)])
        graph.critical_path()
        self.assertEqual((graph.topo_runs, graph.schedule_runs, graph.critical_runs), (0, 0, 1))

    def test_zero_weight_back_edge_towards_source_not_chosen_when_not_tight(self) -> None:
        # a -> b (0), a -> c (4), b -> c (0): b is not critical (latest 4).
        graph = build(["a", "b", "c"], [("a", "b", 0), ("a", "c", 4), ("b", "c", 0)])
        self.assertEqual(
            graph.schedule(),
            [
                "a: earliest=0, latest=0, slack=0",
                "b: earliest=0, latest=4, slack=4",
                "c: earliest=4, latest=4, slack=0",
            ],
        )
        self.assertEqual(graph.critical_path(), "[a, c] = 4")


class ClearTests(unittest.TestCase):
    def test_clear_resets_state_and_last_results_keeps_counters(self) -> None:
        graph = build(["a", "b", "c"], [("a", "b", 2), ("a", "c", 1)])
        graph.toposort()
        graph.schedule()
        graph.critical_path()
        graph.add_edge("a", "b", 1)  # parallel edge
        graph.clear()
        self.assertEqual(graph.vertex_count, 0)
        self.assertEqual(graph.edge_count, 0)
        self.assertIsNone(graph.last_duration)
        self.assertIsNone(graph.last_order)
        self.assertIsNone(graph.last_critical_path)
        self.assertTrue(graph.query_empty())
        self.assertEqual(graph.adds, 6)
        self.assertEqual(graph.topo_runs, 1)
        self.assertEqual(graph.schedule_runs, 1)
        self.assertEqual(graph.critical_runs, 1)
        self.assertGreater(graph.comparisons, 0)
        self.assertGreater(graph.edges_examined, 0)

    def test_reuse_after_clear(self) -> None:
        graph = build(["a", "b"], [("a", "b", 2)])
        graph.clear()
        graph.add_vertex("x")
        graph.add_vertex("y")
        graph.add_edge("x", "y", 4)
        self.assertEqual(graph.toposort(), "[x, y]")
        self.assertEqual(graph.critical_path(), "[x, y] = 4")
