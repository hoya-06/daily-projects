"""Tests for the weighted graph: adjacency, BFS, DFS, components and Dijkstra."""

from __future__ import annotations

import random
import unittest

from graphops.errors import GraphError
from graphops.graph import MAX_WEIGHT, Graph, MinHeap


def build_undirected(edges, extra_vertices=()):
    graph = Graph("undirected")
    for name in extra_vertices:
        graph.add_vertex(name)
    for u, v, w in edges:
        graph.add_edge(u, v, w)
    return graph


def build_directed(edges, extra_vertices=()):
    graph = Graph("directed")
    for name in extra_vertices:
        graph.add_vertex(name)
    for u, v, w in edges:
        graph.add_edge(u, v, w)
    return graph


class MinHeapTests(unittest.TestCase):
    def test_empty_heap(self) -> None:
        heap = MinHeap()
        self.assertTrue(heap.is_empty())
        self.assertEqual(len(heap), 0)

    def test_orders_by_distance_then_index(self) -> None:
        heap = MinHeap()
        for entry in [(5, 1), (2, 3), (2, 1), (7, 0), (1, 4)]:
            heap.push(*entry)
        popped = []
        while not heap.is_empty():
            popped.append(heap.pop())
        self.assertEqual(popped, [(1, 4), (2, 1), (2, 3), (5, 1), (7, 0)])

    def test_push_pop_interleaved(self) -> None:
        heap = MinHeap()
        heap.push(10, 0)
        heap.push(3, 1)
        self.assertEqual(heap.pop(), (3, 1))
        heap.push(1, 2)
        heap.push(3, 0)
        self.assertEqual(heap.pop(), (1, 2))
        self.assertEqual(heap.pop(), (3, 0))
        self.assertEqual(heap.pop(), (10, 0))
        self.assertTrue(heap.is_empty())

    def test_reverse_insertion(self) -> None:
        heap = MinHeap()
        for value in range(30, 0, -1):
            heap.push(value, value)
        previous = -1
        while not heap.is_empty():
            distance, _ = heap.pop()
            self.assertGreater(distance, previous)
            previous = distance


class UndirectedBasicsTests(unittest.TestCase):
    def test_empty_graph(self) -> None:
        graph = Graph()
        self.assertEqual(graph.variant, "undirected")
        self.assertEqual(graph.vertex_count, 0)
        self.assertEqual(graph.edge_count, 0)
        self.assertEqual(graph.vertex_names(), [])
        self.assertEqual(graph.dump_lines(), [])
        self.assertTrue(graph.query_empty())
        self.assertEqual(graph.components(), [])

    def test_unknown_variant_rejected(self) -> None:
        with self.assertRaises(ValueError):
            Graph("mixed")

    def test_add_vertex(self) -> None:
        graph = Graph()
        graph.add_vertex("b")
        graph.add_vertex("a")
        self.assertEqual(graph.vertex_count, 2)
        self.assertEqual(graph.vertex_names(), ["a", "b"])
        self.assertEqual(graph.adds, 1 + 1)

    def test_add_duplicate_vertex_errors(self) -> None:
        graph = Graph()
        graph.add_vertex("a")
        with self.assertRaises(GraphError) as caught:
            graph.add_vertex("a")
        self.assertEqual(str(caught.exception), "vertex 'a' already exists.")
        self.assertEqual(graph.adds, 1)

    def test_add_edge_auto_adds_vertices(self) -> None:
        graph = Graph()
        graph.add_edge("b", "a", 3)
        self.assertEqual(graph.vertex_names(), ["a", "b"])
        self.assertEqual(graph.edge_count, 1)
        self.assertEqual(graph.adds, 1)
        self.assertEqual(graph.degree("a"), 1)
        self.assertEqual(graph.degree("b"), 1)

    def test_undirected_edge_is_stored_both_ways(self) -> None:
        graph = build_undirected([("a", "b", 4)])
        self.assertTrue(graph.has_edge("a", "b"))
        self.assertTrue(graph.has_edge("b", "a"))
        self.assertEqual(graph.neighbors("a"), [("b", 4)])
        self.assertEqual(graph.neighbors("b"), [("a", 4)])
        self.assertEqual(graph.edge_count, 1)

    def test_neighbors_sorted_by_code_point(self) -> None:
        graph = build_undirected(
            [("m", "👋", 1), ("m", "b", 2), ("m", "안녕", 3), ("m", "\ue000", 4), ("m", "a", 5)]
        )
        self.assertEqual(
            graph.neighbors("m"),
            [("a", 5), ("b", 2), ("안녕", 3), ("\ue000", 4), ("👋", 1)],
        )

    def test_add_edge_replaces_weight(self) -> None:
        graph = build_undirected([("a", "b", 4)])
        graph.add_edge("a", "b", 9)
        self.assertEqual(graph.neighbors("a"), [("b", 9)])
        self.assertEqual(graph.neighbors("b"), [("a", 9)])
        self.assertEqual(graph.edge_count, 1)
        self.assertEqual(graph.adds, 2)
        graph.add_edge("b", "a", 2)
        self.assertEqual(graph.neighbors("a"), [("b", 2)])
        self.assertEqual(graph.edge_count, 1)

    def test_self_loop_rejected(self) -> None:
        graph = Graph()
        with self.assertRaises(GraphError) as caught:
            graph.add_edge("a", "a", 1)
        self.assertEqual(str(caught.exception), "self-loop on 'a' is not allowed.")
        self.assertEqual(graph.vertex_count, 0)
        self.assertEqual(graph.adds, 0)

    def test_remove_edge(self) -> None:
        graph = build_undirected([("a", "b", 4), ("b", "c", 1)])
        graph.remove_edge("a", "b")
        self.assertFalse(graph.has_edge("a", "b"))
        self.assertFalse(graph.has_edge("b", "a"))
        self.assertEqual(graph.edge_count, 1)
        self.assertEqual(graph.removes, 1)
        self.assertEqual(graph.degree("a"), 0)
        self.assertEqual(graph.degree("b"), 1)
        graph.remove_edge("c", "b")
        self.assertEqual(graph.edge_count, 0)
        self.assertEqual(graph.removes, 2)

    def test_remove_missing_edge_errors(self) -> None:
        graph = build_undirected([("a", "b", 1)])
        for u, v in (("a", "z"), ("z", "a"), ("a", "a")):
            with self.assertRaises(GraphError) as caught:
                graph.remove_edge(u, v)
            self.assertEqual(str(caught.exception), f"edge '{u}' -> '{v}' not found.")
        self.assertEqual(graph.removes, 0)

    def test_has_edge_missing_vertex_is_false(self) -> None:
        graph = build_undirected([("a", "b", 1)])
        self.assertFalse(graph.has_edge("a", "z"))
        self.assertFalse(graph.has_edge("z", "z"))
        self.assertFalse(graph.has_edge("a", "a"))

    def test_neighbors_missing_vertex_errors(self) -> None:
        graph = Graph()
        with self.assertRaises(GraphError) as caught:
            graph.neighbors("ghost")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")

    def test_degree_missing_vertex_errors(self) -> None:
        graph = Graph()
        with self.assertRaises(GraphError) as caught:
            graph.degree("ghost")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")

    def test_unicode_and_nul_vertex_names(self) -> None:
        graph = Graph()
        graph.add_edge("안녕", "a\x00b", 2)
        graph.add_edge("👋", "a\x00b", 3)
        self.assertEqual(graph.vertex_names(), ["a\x00b", "안녕", "👋"])
        self.assertEqual(graph.neighbors("a\x00b"), [("안녕", 2), ("👋", 3)])
        self.assertTrue(graph.has_edge("안녕", "a\x00b"))

    def test_dump_lines(self) -> None:
        graph = build_undirected([("b", "a", 2)], extra_vertices=["z"])
        graph.add_edge("b", "c", 1)
        self.assertEqual(
            graph.dump_lines(),
            ["a: [b(2)]", "b: [a(2), c(1)]", "c: [b(1)]", "z: []"],
        )

    def test_clear_keeps_counters(self) -> None:
        graph = build_undirected([("a", "b", 1)])
        graph.query_vertices()
        graph.clear()
        self.assertEqual(graph.vertex_count, 0)
        self.assertEqual(graph.edge_count, 0)
        self.assertEqual(graph.adds, 1)
        self.assertEqual(graph.lookups, 1)
        graph.add_edge("c", "d", 2)
        self.assertEqual(graph.vertex_count, 2)

    def test_query_counters(self) -> None:
        graph = build_undirected([("a", "b", 1)])
        self.assertEqual(graph.query_vertices(), 2)
        self.assertEqual(graph.query_edges(), 1)
        self.assertFalse(graph.query_empty())
        self.assertEqual(graph.lookups, 3)


class DirectedBasicsTests(unittest.TestCase):
    def test_directed_edge_is_one_way(self) -> None:
        graph = build_directed([("a", "b", 4)])
        self.assertTrue(graph.has_edge("a", "b"))
        self.assertFalse(graph.has_edge("b", "a"))
        self.assertEqual(graph.neighbors("a"), [("b", 4)])
        self.assertEqual(graph.neighbors("b"), [])
        self.assertEqual(graph.degree("a"), 1)
        self.assertEqual(graph.degree("b"), 0)
        self.assertEqual(graph.edge_count, 1)

    def test_reverse_arc_is_a_separate_edge(self) -> None:
        graph = build_directed([("a", "b", 4)])
        graph.add_edge("b", "a", 7)
        self.assertEqual(graph.edge_count, 2)
        self.assertEqual(graph.neighbors("a"), [("b", 4)])
        self.assertEqual(graph.neighbors("b"), [("a", 7)])

    def test_remove_directed_edge_only(self) -> None:
        graph = build_directed([("a", "b", 4), ("b", "a", 7)])
        graph.remove_edge("a", "b")
        self.assertFalse(graph.has_edge("a", "b"))
        self.assertTrue(graph.has_edge("b", "a"))
        self.assertEqual(graph.edge_count, 1)

    def test_replace_directed_weight(self) -> None:
        graph = build_directed([("a", "b", 1)])
        graph.add_edge("a", "b", 5)
        self.assertEqual(graph.neighbors("a"), [("b", 5)])
        self.assertEqual(graph.edge_count, 1)

    def test_dump_directed(self) -> None:
        graph = build_directed([("a", "b", 1), ("a", "c", 2)])
        self.assertEqual(
            graph.dump_lines(), ["a: [b(1), c(2)]", "b: []", "c: []"]
        )


class TraversalTests(unittest.TestCase):
    def setUp(self) -> None:
        # a - b - d - f, a - c - e, c - d, plus isolated x
        self.edges = [
            ("a", "b", 1),
            ("a", "c", 1),
            ("b", "d", 1),
            ("c", "d", 1),
            ("c", "e", 1),
            ("d", "f", 1),
            ("e", "f", 1),
        ]

    def test_bfs_order(self) -> None:
        graph = build_undirected(self.edges, extra_vertices=["x"])
        self.assertEqual(graph.bfs("a"), ["a", "b", "c", "d", "e", "f"])
        self.assertEqual(graph.bfs("d"), ["d", "b", "c", "f", "a", "e"])
        self.assertEqual(graph.bfs("x"), ["x"])

    def test_dfs_order_iterative_reverse_pushes(self) -> None:
        graph = build_undirected(self.edges, extra_vertices=["x"])
        self.assertEqual(graph.dfs("a"), ["a", "b", "d", "f", "e", "c"])
        self.assertEqual(graph.dfs("x"), ["x"])

    def test_dfs_on_cycle_marks_when_pushed(self) -> None:
        graph = build_undirected([("a", "b", 1), ("b", "c", 1), ("c", "a", 1), ("c", "d", 1)])
        self.assertEqual(graph.dfs("a"), ["a", "b", "c", "d"])

    def test_directed_bfs_and_dfs_follow_arcs(self) -> None:
        graph = build_directed([("a", "b", 1), ("a", "c", 1), ("c", "d", 1), ("b", "e", 1)])
        self.assertEqual(graph.bfs("a"), ["a", "b", "c", "e", "d"])
        self.assertEqual(graph.dfs("a"), ["a", "b", "e", "c", "d"])
        self.assertEqual(graph.bfs("e"), ["e"])

    def test_bfs_marks_on_enqueue(self) -> None:
        graph = build_undirected(
            [("s", "a", 1), ("s", "b", 1), ("a", "c", 1), ("b", "c", 1)]
        )
        self.assertEqual(graph.bfs("s"), ["s", "a", "b", "c"])

    def test_traversal_counts(self) -> None:
        graph = build_undirected(self.edges)
        graph.bfs("a")
        graph.dfs("a")
        graph.connected("a", "f")
        graph.components()
        self.assertEqual(graph.traversals, 4)

    def test_missing_start_errors(self) -> None:
        graph = build_undirected(self.edges)
        for method in (graph.bfs, graph.dfs):
            with self.assertRaises(GraphError) as caught:
                method("ghost")
            self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")

    def test_connected_undirected_is_symmetric(self) -> None:
        graph = build_undirected(self.edges, extra_vertices=["x"])
        self.assertTrue(graph.connected("a", "f"))
        self.assertTrue(graph.connected("f", "a"))
        self.assertTrue(graph.connected("a", "a"))
        self.assertFalse(graph.connected("a", "x"))
        self.assertFalse(graph.connected("x", "a"))
        self.assertTrue(graph.connected("x", "x"))

    def test_connected_directed_is_asymmetric(self) -> None:
        graph = build_directed([("a", "b", 1), ("b", "c", 1)])
        self.assertTrue(graph.connected("a", "c"))
        self.assertFalse(graph.connected("c", "a"))
        self.assertFalse(graph.connected("a", "a") is False)

    def test_connected_missing_errors_check_first_argument_first(self) -> None:
        graph = build_undirected([("a", "b", 1)])
        with self.assertRaises(GraphError) as caught:
            graph.connected("ghost", "a")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")
        with self.assertRaises(GraphError) as caught:
            graph.connected("a", "ghost")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")
        with self.assertRaises(GraphError) as caught:
            graph.connected("x", "y")
        self.assertEqual(str(caught.exception), "vertex 'x' not found.")

    def test_components_undirected(self) -> None:
        graph = build_undirected(
            [("b", "c", 1), ("a", "b", 1), ("e", "d", 1)], extra_vertices=["z"]
        )
        self.assertEqual(graph.components(), [["a", "b", "c"], ["d", "e"], ["z"]])

    def test_components_directed_are_weak(self) -> None:
        # a -> b -> c and d -> c connects {a, b, c, d}; e -> f is separate
        graph = build_directed(
            [("a", "b", 1), ("b", "c", 1), ("d", "c", 1), ("e", "f", 1)],
            extra_vertices=["g"],
        )
        self.assertEqual(
            graph.components(), [["a", "b", "c", "d"], ["e", "f"], ["g"]]
        )

    def test_components_empty(self) -> None:
        self.assertEqual(Graph("directed").components(), [])

    def test_components_isolated_vertices(self) -> None:
        graph = Graph()
        for name in ("c", "a", "b"):
            graph.add_vertex(name)
        self.assertEqual(graph.components(), [["a"], ["b"], ["c"]])


class DijkstraTests(unittest.TestCase):
    def setUp(self) -> None:
        # Classic CLRS-style example (undirected)
        self.edges = [
            ("a", "b", 4),
            ("a", "c", 1),
            ("b", "c", 2),
            ("b", "d", 5),
            ("c", "d", 8),
            ("c", "e", 10),
            ("d", "e", 2),
            ("d", "f", 6),
            ("e", "f", 3),
        ]

    def test_distances_undirected(self) -> None:
        graph = build_undirected(self.edges)
        self.assertEqual(
            graph.distances("a"),
            [
                ("a", 0),
                ("b", 3),
                ("c", 1),
                ("d", 8),
                ("e", 10),
                ("f", 13),
            ],
        )

    def test_distances_directed(self) -> None:
        graph = build_directed(self.edges)
        self.assertEqual(
            graph.distances("c"),
            [("a", None), ("b", None), ("c", 0), ("d", 8), ("e", 10), ("f", 13)],
        )

    def test_shortest_path(self) -> None:
        graph = build_undirected(self.edges)
        self.assertEqual(graph.shortest_path("a", "f"), (["a", "c", "b", "d", "e", "f"], 13))
        self.assertEqual(graph.shortest_path("f", "a"), (["f", "e", "d", "b", "c", "a"], 13))
        self.assertEqual(graph.shortest_path("a", "a"), (["a"], 0))

    def test_shortest_path_directed(self) -> None:
        graph = build_directed(self.edges)
        self.assertEqual(graph.shortest_path("a", "f"), (["a", "c", "e", "f"], 14))
    def test_unreachable_shortest_path_errors(self) -> None:
        graph = build_undirected(self.edges, extra_vertices=["z"])
        with self.assertRaises(GraphError) as caught:
            graph.shortest_path("a", "z")
        self.assertEqual(str(caught.exception), "no path from 'a' to 'z'.")

    def test_directed_unreachable_errors(self) -> None:
        graph = build_directed(self.edges)
        with self.assertRaises(GraphError) as caught:
            graph.shortest_path("f", "a")
        self.assertEqual(str(caught.exception), "no path from 'f' to 'a'.")

    def test_missing_start_and_end_errors(self) -> None:
        graph = build_undirected(self.edges)
        with self.assertRaises(GraphError) as caught:
            graph.distances("ghost")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")
        with self.assertRaises(GraphError) as caught:
            graph.shortest_path("ghost", "a")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")
        with self.assertRaises(GraphError) as caught:
            graph.shortest_path("a", "ghost")
        self.assertEqual(str(caught.exception), "vertex 'ghost' not found.")

    def test_zero_weight_edges(self) -> None:
        graph = build_directed([("a", "b", 0), ("b", "c", 0), ("a", "c", 5)])
        self.assertEqual(
            graph.distances("a"), [("a", 0), ("b", 0), ("c", 0)]
        )
        self.assertEqual(graph.shortest_path("a", "c"), (["a", "b", "c"], 0))

    def test_disconnected_vertices_are_unreachable(self) -> None:
        graph = build_undirected([("a", "b", 2)], extra_vertices=["z"])
        self.assertEqual(
            graph.distances("a"), [("a", 0), ("b", 2), ("z", None)]
        )

    def test_tie_break_is_deterministic_by_vertex_name(self) -> None:
        # a -> b (1) -> d (1) and a -> c (1) -> d (1): both paths cost 2.
        # The heap settles b before c, so the path through b wins.
        graph = build_directed(
            [("a", "b", 1), ("a", "c", 1), ("b", "d", 1), ("c", "d", 1)]
        )
        self.assertEqual(graph.shortest_path("a", "d"), (["a", "b", "d"], 2))
        # Equal distance entries pop in vertex-name order: smaller name first.
        graph2 = build_directed(
            [("a", "z", 1), ("a", "b", 1), ("z", "d", 1), ("b", "d", 1)]
        )
        self.assertEqual(graph2.shortest_path("a", "d"), (["a", "b", "d"], 2))

    def test_self_edge_not_possible_but_cycle_does_not_loop_forever(self) -> None:
        graph = build_undirected([("a", "b", 1), ("b", "c", 1), ("c", "a", 1)])
        self.assertEqual(graph.distances("a"), [("a", 0), ("b", 1), ("c", 1)])

    def test_dijkstra_counters(self) -> None:
        graph = build_directed([("a", "b", 2), ("a", "c", 5), ("b", "c", 1)])
        graph.distances("a")
        # start push 1; a settles both edges: b=2 push, c=5 push (2 pushes)
        # b settles: c=3 < 5 push (1 push); c settles one edge (no push)
        self.assertEqual(graph.dijkstra_runs, 1)
        self.assertEqual(graph.relaxations, 3)
        self.assertEqual(graph.heap_pushes, 4)
        self.assertEqual(graph.heap_pops, 4)

    def test_stale_heap_entry_is_counted_in_pops(self) -> None:
        graph = build_directed([("a", "b", 10), ("a", "c", 1), ("c", "b", 1)])
        graph.shortest_path("a", "b")
        self.assertEqual(graph.heap_pushes, 4)  # a, b(10), c(1), b(2)
        self.assertEqual(graph.heap_pops, 4)  # a, c(1), b(2), b(10) stale skipped
        self.assertEqual(graph.relaxations, 3)

    def test_weight_sum_overflow_errors(self) -> None:
        graph = build_directed(
            [("a", "b", MAX_WEIGHT), ("b", "c", 1)]
        )
        with self.assertRaises(GraphError) as caught:
            graph.distances("a")
        self.assertEqual(
            str(caught.exception),
            f"distance overflow on edge 'b' -> 'c'.",
        )

    def test_weight_sum_exactly_max_is_allowed(self) -> None:
        graph = build_directed([("a", "b", MAX_WEIGHT - 1), ("b", "c", 1)])
        self.assertEqual(
            graph.distances("a"),
            [("a", 0), ("b", MAX_WEIGHT - 1), ("c", MAX_WEIGHT)],
        )

    def test_dijkstra_runs_counter(self) -> None:
        graph = build_undirected([("a", "b", 1)])
        graph.distances("a")
        graph.shortest_path("a", "b")
        self.assertEqual(graph.dijkstra_runs, 2)

    def test_dijkstra_stress_chain(self) -> None:
        graph = Graph("undirected")
        count = 300
        for index in range(count - 1):
            graph.add_edge(f"v{index:03d}", f"v{index + 1:03d}", 2)
        distances = graph.distances("v000")
        self.assertEqual(distances[-1][1], (count - 1) * 2)
        path, total = graph.shortest_path("v000", f"v{count - 1:03d}")
        self.assertEqual(total, (count - 1) * 2)
        self.assertEqual(len(path), count)


class RandomizedModelTests(unittest.TestCase):
    """Compares the graph against a tiny independent reference model."""

    def _reference(self, variant, names, edges, start):
        # Simple O(V^2) Dijkstra over dicts (reference only, not the code under test).
        adjacency = {name: [] for name in names}
        for u, v, w in edges:
            adjacency[u].append((v, w))
            if variant == "undirected":
                adjacency[v].append((u, w))
        for name in adjacency:
            adjacency[name].sort()
        inf = None
        dist = {name: inf for name in names}
        dist[start] = 0
        settled = set()
        while True:
            best = None
            for name in names:
                if name in settled or dist[name] is None:
                    continue
                if best is None or (dist[name], name) < (dist[best], best):
                    best = name
            if best is None:
                break
            settled.add(best)
            for neighbor, weight in adjacency[best]:
                candidate = dist[best] + weight
                if dist[neighbor] is None or candidate < dist[neighbor]:
                    dist[neighbor] = candidate
        return [(name, dist[name]) for name in names]

    def test_random_graphs_match_reference(self) -> None:
        rng = random.Random(20261225)
        for variant in ("undirected", "directed"):
            for _ in range(30):
                vertex_count = rng.randint(1, 12)
                names = sorted(rng.sample([f"v{i}" for i in range(20)], vertex_count))
                graph = Graph(variant)
                for name in names:
                    graph.add_vertex(name)
                edges = []
                seen = set()
                for _ in range(rng.randint(0, 25)):
                    u = rng.choice(names)
                    v = rng.choice(names)
                    if u == v:
                        continue
                    key = (u, v) if variant == "directed" else tuple(sorted((u, v)))
                    if key in seen:
                        continue
                    seen.add(key)
                    weight = rng.choice([0, 1, 2, 3, 5, 9, 25])
                    graph.add_edge(u, v, weight)
                    edges.append((u, v, weight))
                for start in names:
                    expected = self._reference(variant, names, edges, start)
                    self.assertEqual(graph.distances(start), expected, f"{variant} {edges} {start}")
                # BFS reachable set equals Dijkstra reachable set.
                start = names[0]
                reached = {name for name, d in graph.distances(start) if d is not None}
                self.assertEqual(set(graph.bfs(start)), reached)
                self.assertEqual(set(graph.dfs(start)), reached)

    def test_random_removals_and_weight_updates_keep_model(self) -> None:
        rng = random.Random(1313)
        graph = Graph("undirected")
        model = {}
        names = ["a", "b", "c", "d", "e", "f"]
        for name in names:
            graph.add_vertex(name)
        for _ in range(120):
            u, v = rng.sample(names, 2)
            action = rng.choice(["add", "add", "add", "remove"])
            if action == "add":
                weight = rng.randint(0, 20)
                graph.add_edge(u, v, weight)
                model[tuple(sorted((u, v)))] = weight
            else:
                key = tuple(sorted((u, v)))
                if key in model:
                    graph.remove_edge(u, v)
                    del model[key]
                else:
                    with self.assertRaises(GraphError):
                        graph.remove_edge(u, v)
            for name in names:
                expected = sorted(
                    (b if a == name else a, w)
                    for (a, b), w in model.items()
                    if a == name or b == name
                )
                self.assertEqual(graph.neighbors(name), expected)
            self.assertEqual(graph.edge_count, len(model))


if __name__ == "__main__":
    unittest.main()
