"""A weighted graph built from scratch with sorted adjacency lists.

The graph is a **sorted array of vertices**, each holding a **sorted array of
outgoing edges** ``(neighbor name, weight)`` ordered by neighbor name in
Unicode code-point order. There is no hash map and no library graph: a vertex
is found by binary search over the vertex array, an edge by binary search
over a vertex's edge array, and every traversal walks the edges in that
sorted order — so Python, Java and C build the same structure, visit the same
vertices in the same order and produce the same counters byte for byte.

Two variants exist behind ``--variant``:

* ``undirected`` (default) — ``addEdge U V W`` stores one edge counted once in
  ``edges`` and one adjacency entry in each of ``U`` and ``V``; ``degree V`` is
  the number of adjacent vertices.
* ``directed`` — ``addEdge U V W`` stores one arc ``U -> V`` counted once in
  ``edges``; ``degree V`` is the out-degree. ``neighbors``, ``bfs``, ``dfs``,
  ``connected`` and the Dijkstra commands follow outgoing arcs only, while
  ``components`` reports **weakly connected components** (each arc is treated
  as connecting its two endpoints, ignoring direction).

Rules shared by both variants:

* Vertex names are single non-blank tokens ordered by **Unicode code point**
  (Python ``str`` order; explicit code-point comparison in Java; UTF-8 byte
  order in C, which preserves code-point order and keeps embedded NULs
  distinct through explicit lengths).
* Weights are non-negative signed 64-bit integers (``0`` to
  ``9223372036854775807``). The parser rejects anything else before the
  script runs.
* Self-loops are rejected with a runtime error
  ``self-loop on 'U' is not allowed.``; parallel edges are not a thing:
  ``addEdge`` on an existing edge replaces its weight.
* ``addEdge`` automatically creates any missing endpoint vertex.

Dijkstra's algorithm uses a **hand-written binary min-heap** (no ``heapq`` /
``PriorityQueue``): an array-backed complete binary tree of
``(distance, vertex index)`` entries ordered by distance and then by vertex
index (the vertex array is sorted by name, so index order is code-point
order). Entries are pushed lazily on every strict distance improvement; a
popped entry for an already-settled vertex is stale and skipped. Edges are
relaxed in sorted neighbor order and only a **strict** improvement updates a
distance or predecessor, so ties are resolved deterministically: the heap
settles the smaller vertex name first and the first equal-cost path found
wins.

Counter rules (identical in all three languages):

* ``adds`` — successful ``addVertex`` and ``addEdge`` commands (an edge whose
  weight was replaced still counts).
* ``removes`` — successful ``removeEdge`` commands.
* ``lookups`` — ``hasEdge``, ``neighbors``, ``degree``, ``vertices``,
  ``edges`` and ``empty`` commands.
* ``traversals`` — ``bfs``, ``dfs``, ``connected`` and ``components``
  commands.
* ``dijkstraRuns`` — ``distances`` and ``shortestPath`` commands.
* ``relaxations`` — every outgoing edge examined from a settled vertex during
  Dijkstra (an undirected edge is examined once from each endpoint).
* ``heapPushes`` / ``heapPops`` — every entry pushed into, and popped from,
  the binary min-heap (stale pops included).
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import GraphError

#: The two graph variants accepted by ``--variant``.
VARIANTS = ("undirected", "directed")

#: Largest weight and largest distance: 2^63 - 1.
MAX_WEIGHT = 9223372036854775807


class Vertex:
    """One vertex: its name and its sorted outgoing edges ``(neighbor, weight)``."""

    __slots__ = ("name", "edges")

    def __init__(self, name: str) -> None:
        self.name = name
        self.edges: List[Tuple[str, int]] = []


class MinHeap:
    """Array-backed binary min-heap of ``(distance, vertex index)`` pairs.

    Entries compare by distance first, then by vertex index — which is the
    vertex's code-point rank, because the vertex array is kept sorted by
    name. That tie-break makes heap order fully deterministic across the
    three languages.
    """

    __slots__ = ("_items",)

    def __init__(self) -> None:
        self._items: List[Tuple[int, int]] = []

    def __len__(self) -> int:
        return len(self._items)

    def is_empty(self) -> bool:
        return not self._items

    def push(self, distance: int, vertex: int) -> None:
        """Appends the entry and sifts it up while it precedes its parent."""
        items = self._items
        items.append((distance, vertex))
        index = len(items) - 1
        while index > 0:
            parent = (index - 1) // 2
            if not items[index] < items[parent]:
                break
            items[index], items[parent] = items[parent], items[index]
            index = parent

    def pop(self) -> Tuple[int, int]:
        """Removes and returns the smallest entry (the heap must not be empty)."""
        items = self._items
        top = items[0]
        last = items.pop()
        if items:
            items[0] = last
            index = 0
            count = len(items)
            while True:
                left = 2 * index + 1
                if left >= count:
                    break
                right = left + 1
                best = left
                if right < count and items[right] < items[left]:
                    best = right
                if not items[best] < items[index]:
                    break
                items[index], items[best] = items[best], items[index]
                index = best
        return top


class Graph:
    """Weighted directed or undirected graph with deterministic counters."""

    def __init__(self, variant: str = "undirected") -> None:
        if variant not in VARIANTS:
            raise ValueError(f"unknown variant '{variant}'")
        self.variant = variant
        self.vertices: List[Vertex] = []
        self.edge_count = 0
        self.adds = 0
        self.removes = 0
        self.lookups = 0
        self.traversals = 0
        self.dijkstra_runs = 0
        self.relaxations = 0
        self.heap_pushes = 0
        self.heap_pops = 0

    # -- lookup helpers -------------------------------------------------------

    @property
    def vertex_count(self) -> int:
        return len(self.vertices)

    def vertex_names(self) -> List[str]:
        """Every vertex name in code-point order (no counters change)."""
        return [vertex.name for vertex in self.vertices]

    def _find_vertex(self, name: str) -> Tuple[int, bool]:
        """Returns ``(index, found)``; index is where a new vertex belongs."""
        vertices = self.vertices
        low = 0
        high = len(vertices)
        while low < high:
            middle = (low + high) // 2
            if vertices[middle].name < name:
                low = middle + 1
            else:
                high = middle
        if low < len(vertices) and vertices[low].name == name:
            return low, True
        return low, False

    def _require_vertex(self, name: str) -> int:
        index, found = self._find_vertex(name)
        if not found:
            raise GraphError(f"vertex '{name}' not found.")
        return index

    @staticmethod
    def _find_edge(vertex: Vertex, neighbor: str) -> Tuple[int, bool]:
        """Returns ``(index, found)``; index is where a new edge belongs."""
        edges = vertex.edges
        low = 0
        high = len(edges)
        while low < high:
            middle = (low + high) // 2
            if edges[middle][0] < neighbor:
                low = middle + 1
            else:
                high = middle
        if low < len(edges) and edges[low][0] == neighbor:
            return low, True
        return low, False

    def _ensure_vertex(self, name: str) -> int:
        index, found = self._find_vertex(name)
        if found:
            return index
        self.vertices.insert(index, Vertex(name))
        return index

    def _set_edge(self, vertex_index: int, neighbor: str, weight: int) -> bool:
        """Adds or replaces the edge; returns whether a new edge was created."""
        vertex = self.vertices[vertex_index]
        edge_index, found = self._find_edge(vertex, neighbor)
        if found:
            vertex.edges[edge_index] = (neighbor, weight)
            return False
        vertex.edges.insert(edge_index, (neighbor, weight))
        return True

    # -- mutation -------------------------------------------------------------

    def add_vertex(self, name: str) -> None:
        """Adds an isolated vertex; an existing name is a runtime error."""
        index, found = self._find_vertex(name)
        if found:
            raise GraphError(f"vertex '{name}' already exists.")
        self.vertices.insert(index, Vertex(name))
        self.adds += 1

    def add_edge(self, from_name: str, to_name: str, weight: int) -> None:
        """Adds an edge or replaces its weight; missing endpoints are created."""
        if from_name == to_name:
            raise GraphError(f"self-loop on '{from_name}' is not allowed.")
        self._ensure_vertex(from_name)
        self._ensure_vertex(to_name)
        # Look the indices up again: inserting the second endpoint may have
        # shifted the first one inside the sorted vertex array.
        from_index, _ = self._find_vertex(from_name)
        to_index, _ = self._find_vertex(to_name)
        created = self._set_edge(from_index, to_name, weight)
        if self.variant == "undirected":
            self._set_edge(to_index, from_name, weight)
        if created:
            self.edge_count += 1
        self.adds += 1

    def remove_edge(self, from_name: str, to_name: str) -> None:
        """Removes the edge; a missing edge is a runtime error."""
        from_index, from_found = self._find_vertex(from_name)
        if not from_found:
            raise GraphError(f"edge '{from_name}' -> '{to_name}' not found.")
        vertex = self.vertices[from_index]
        edge_index, found = self._find_edge(vertex, to_name)
        if not found:
            raise GraphError(f"edge '{from_name}' -> '{to_name}' not found.")
        del vertex.edges[edge_index]
        if self.variant == "undirected":
            to_index, _ = self._find_vertex(to_name)
            back_vertex = self.vertices[to_index]
            back_index, back_found = self._find_edge(back_vertex, from_name)
            if back_found:  # pragma: no cover - undirected edges are symmetric
                del back_vertex.edges[back_index]
        self.edge_count -= 1
        self.removes += 1

    def clear(self) -> None:
        """Removes every vertex and edge; counters and peaks are kept."""
        self.vertices = []
        self.edge_count = 0

    # -- queries --------------------------------------------------------------

    def has_edge(self, from_name: str, to_name: str) -> bool:
        """Whether the edge ``from -> to`` exists (missing vertices are false)."""
        self.lookups += 1
        from_index, from_found = self._find_vertex(from_name)
        if not from_found:
            return False
        _, found = self._find_edge(self.vertices[from_index], to_name)
        return found

    def neighbors(self, name: str) -> List[Tuple[str, int]]:
        """Outgoing edges of *name* in code-point order; missing vertex errors."""
        self.lookups += 1
        index = self._require_vertex(name)
        return list(self.vertices[index].edges)

    def degree(self, name: str) -> int:
        """Out-degree (directed) or degree (undirected); missing vertex errors."""
        self.lookups += 1
        index = self._require_vertex(name)
        return len(self.vertices[index].edges)

    def query_vertices(self) -> int:
        """``vertices`` command: vertex count, counted as a lookup."""
        self.lookups += 1
        return len(self.vertices)

    def query_edges(self) -> int:
        """``edges`` command: edge count, counted as a lookup."""
        self.lookups += 1
        return self.edge_count

    def query_empty(self) -> bool:
        """``empty`` command: whether there are no vertices, counted as a lookup."""
        self.lookups += 1
        return len(self.vertices) == 0

    def dump_lines(self) -> List[str]:
        """One line per vertex in code-point order: ``name: [n(w), ...]``."""
        lines: List[str] = []
        for vertex in self.vertices:
            edges = ", ".join(f"{neighbor}({weight})" for neighbor, weight in vertex.edges)
            lines.append(f"{vertex.name}: [{edges}]")
        return lines

    # -- traversals -----------------------------------------------------------

    def bfs(self, start: str) -> List[str]:
        """Breadth-first order from *start*, neighbours visited in code-point order."""
        self.traversals += 1
        start_index = self._require_vertex(start)
        count = len(self.vertices)
        visited = [False] * count
        visited[start_index] = True
        queue: List[int] = [start_index]
        head = 0
        order: List[str] = []
        while head < len(queue):
            current = queue[head]
            head += 1
            order.append(self.vertices[current].name)
            for neighbor, _ in self.vertices[current].edges:
                neighbor_index, _ = self._find_vertex(neighbor)
                if not visited[neighbor_index]:
                    visited[neighbor_index] = True
                    queue.append(neighbor_index)
        return order

    def dfs(self, start: str) -> List[str]:
        """Iterative depth-first pre-order from *start* with an explicit stack.

        Neighbours are pushed in reverse code-point order (marking each one
        visited when it is pushed), so the smallest neighbour is popped and
        visited first. No recursion, so deep graphs cannot overflow the stack.
        """
        self.traversals += 1
        start_index = self._require_vertex(start)
        count = len(self.vertices)
        visited = [False] * count
        visited[start_index] = True
        stack: List[int] = [start_index]
        order: List[str] = []
        while stack:
            current = stack.pop()
            order.append(self.vertices[current].name)
            edges = self.vertices[current].edges
            for position in range(len(edges) - 1, -1, -1):
                neighbor = edges[position][0]
                neighbor_index, _ = self._find_vertex(neighbor)
                if not visited[neighbor_index]:
                    visited[neighbor_index] = True
                    stack.append(neighbor_index)
        return order

    def connected(self, from_name: str, to_name: str) -> bool:
        """Whether *to_name* is reachable from *from_name* (directed: along arcs)."""
        self.traversals += 1
        start = self._require_vertex(from_name)
        target = self._require_vertex(to_name)
        if start == target:
            return True
        count = len(self.vertices)
        visited = [False] * count
        visited[start] = True
        stack: List[int] = [start]
        while stack:
            current = stack.pop()
            for neighbor, _ in self.vertices[current].edges:
                neighbor_index, _ = self._find_vertex(neighbor)
                if neighbor_index == target:
                    return True
                if not visited[neighbor_index]:
                    visited[neighbor_index] = True
                    stack.append(neighbor_index)
        return False

    def components(self) -> List[List[str]]:
        """Connected components (directed: weakly connected), each sorted.

        Components are ordered by their smallest vertex name, and each
        component lists its members in code-point order.
        """
        self.traversals += 1
        count = len(self.vertices)
        visited = [False] * count
        result: List[List[str]] = []
        for seed in range(count):
            if visited[seed]:
                continue
            visited[seed] = True
            queue: List[int] = [seed]
            head = 0
            members: List[str] = []
            while head < len(queue):
                current = queue[head]
                head += 1
                members.append(self.vertices[current].name)
                for neighbor, _ in self.vertices[current].edges:
                    neighbor_index, _ = self._find_vertex(neighbor)
                    if not visited[neighbor_index]:
                        visited[neighbor_index] = True
                        queue.append(neighbor_index)
                if self.variant == "directed":
                    # Weak connectivity: also walk incoming arcs backwards.
                    current_name = self.vertices[current].name
                    for other in range(count):
                        if visited[other]:
                            continue
                        _, found = self._find_edge(self.vertices[other], current_name)
                        if found:
                            visited[other] = True
                            queue.append(other)
            members.sort()
            result.append(members)
        return result

    # -- Dijkstra -------------------------------------------------------------

    def _dijkstra(self, start_index: int) -> Tuple[List[bool], List[int], List[int]]:
        """Runs Dijkstra from *start_index* with the hand-written binary min-heap.

        Returns ``(known, dist, prev)``: whether a vertex was reached, its
        shortest distance and the index of its predecessor on the chosen
        shortest path. Raises :class:`GraphError` when a relaxation would
        exceed the signed 64-bit weight range.
        """
        count = len(self.vertices)
        known = [False] * count
        dist = [0] * count
        prev = [-1] * count
        settled = [False] * count
        heap = MinHeap()
        known[start_index] = True
        heap.push(0, start_index)
        self.heap_pushes += 1
        while not heap.is_empty():
            current_distance, current = heap.pop()
            self.heap_pops += 1
            if settled[current]:
                continue
            settled[current] = True
            current_name = self.vertices[current].name
            for neighbor, weight in self.vertices[current].edges:
                self.relaxations += 1
                if current_distance > MAX_WEIGHT - weight:
                    raise GraphError(
                        f"distance overflow on edge '{current_name}' -> '{neighbor}'."
                    )
                candidate = current_distance + weight
                neighbor_index, _ = self._find_vertex(neighbor)
                if not known[neighbor_index] or candidate < dist[neighbor_index]:
                    known[neighbor_index] = True
                    dist[neighbor_index] = candidate
                    prev[neighbor_index] = current
                    heap.push(candidate, neighbor_index)
                    self.heap_pushes += 1
        return known, dist, prev

    def distances(self, start: str) -> List[Tuple[str, Optional[int]]]:
        """Shortest distances from *start* to every vertex (``None`` = unreachable)."""
        self.dijkstra_runs += 1
        start_index = self._require_vertex(start)
        known, dist, _ = self._dijkstra(start_index)
        return [
            (self.vertices[index].name, dist[index] if known[index] else None)
            for index in range(len(self.vertices))
        ]

    def shortest_path(self, start: str, end: str) -> Tuple[List[str], int]:
        """One shortest path from *start* to *end* and its total weight."""
        self.dijkstra_runs += 1
        start_index = self._require_vertex(start)
        end_index = self._require_vertex(end)
        known, dist, prev = self._dijkstra(start_index)
        if not known[end_index]:
            raise GraphError(f"no path from '{start}' to '{end}'.")
        path: List[str] = [self.vertices[end_index].name]
        current = end_index
        while current != start_index:
            current = prev[current]
            path.append(self.vertices[current].name)
        path.reverse()
        return path, dist[end_index]
