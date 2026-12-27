"""A directed weighted graph (DAG model) with Kahn's algorithm and critical path.

The graph is a **sorted array of vertices** — kept ascending by name in
Unicode code-point order — and each vertex holds an **adjacency list of
outgoing edges** ``(neighbor name, weight)`` in insertion order. There is no
hash map, no library heap, no library graph and no library sort:

* A vertex is found by binary search over the vertex array, so the vertex
  **index** is the vertex's rank in code-point order.
* An edge ``addEdge U V W`` stores an arc ``U -> V`` with a non-negative
  int64 weight ``W`` (the duration or lag of the precedence ``U`` before
  ``V``). Missing endpoints are a runtime error, self-loops are rejected and
  **parallel edges are kept** in insertion order: every one of them is counted
  in the in-degree of ``V`` and examined by the passes below.
* **Kahn's algorithm** (``toposort``) is driven by a hand-written
  **array-backed binary min-heap** of vertex indices. The heap is keyed by
  vertex index, which is the vertex's code-point rank, so at every step the
  **code-point-smallest ready vertex** (in-degree 0) is emitted — the same
  topological order, heap push/pop counts and comparison counts in Python,
  Java and C. When fewer than ``|V|`` vertices are emitted the graph has a
  cycle: the vertices still holding an in-degree above zero, in code-point
  order, are reported as ``cycle detected: [u, v, ...].``
* **Forward pass** (``schedule`` and ``criticalPath``): over the topological
  order, ``earliest[v] = max(0, max_{u->v}(earliest[u] + w))``; each sum is
  **checked 64-bit addition** and stops the run with
  ``earliest time overflow on edge 'U' -> 'V'.`` above ``2^63 - 1``. The
  project's **total duration** is ``max_v earliest[v]`` (0 when empty).
* **Backward pass** (reverse topological order):
  ``latest[u] = min(totalDuration, min_{u->v}(latest[v] - w))`` and
  ``slack[v] = latest[v] - earliest[v]``. Because ``latest[v] >= earliest[v]``
  and ``earliest[v] >= w`` for every edge ``u -> v`` once the forward pass
  succeeded, ``latest[v] - w`` is always non-negative and fits in int64.
* **Critical path** (``criticalPath``): the lexicographically smallest (by
  Unicode code point) path from a **critical source** (in-degree 0 and slack
  0) to a **critical sink** along **critical edges** — arcs ``U -> V`` whose
  endpoints both have slack 0 and where ``earliest[U] + w == earliest[V]``.
  Among the critical sources the smallest name starts the path, and at each
  step the smallest critical successor is chosen; every critical vertex with
  outgoing edges has at least one critical edge, so the walk always ends at a
  critical sink and its total weight is the project duration.

Weights are non-negative signed 64-bit integers (``0`` to
``9223372036854775807``), validated by the parser before the script runs.
"""

from __future__ import annotations

from typing import List, Optional, Sequence, Tuple

from .errors import DagError

#: Largest weight and largest duration: 2^63 - 1.
MAX_WEIGHT = 9223372036854775807


def format_names(names: Sequence[str]) -> str:
    """Formats vertex names as ``[a, b]`` (``[]`` when empty)."""
    return "[" + ", ".join(names) + "]"


class Vertex:
    """One vertex: its name and its outgoing edges ``(neighbor, weight)``.

    The edges are kept in insertion order and may include parallel edges to
    the same neighbour.
    """

    __slots__ = ("name", "edges")

    def __init__(self, name: str) -> None:
        self.name = name
        self.edges: List[Tuple[str, int]] = []


class MinHeap:
    """Array-backed binary min-heap of vertex indices (keyed by index).

    The heap holds vertex indices only; because the vertex array is sorted by
    name, index order **is** Unicode code-point order, so the smallest index
    is the code-point-smallest vertex. ``pushes``, ``pops`` and
    ``comparisons`` count the work done, with exactly one comparison per
    sift-up iteration and one for the right-vs-left choice plus one for the
    best-vs-current test per sift-down iteration.
    """

    __slots__ = ("items", "pushes", "pops", "comparisons")

    def __init__(self) -> None:
        self.items: List[int] = []
        self.pushes = 0
        self.pops = 0
        self.comparisons = 0

    def __len__(self) -> int:
        return len(self.items)

    def is_empty(self) -> bool:
        return not self.items

    def push(self, vertex: int) -> None:
        """Appends *vertex* and sifts it up while it precedes its parent."""
        self.pushes += 1
        items = self.items
        items.append(vertex)
        index = len(items) - 1
        while index > 0:
            parent = (index - 1) // 2
            self.comparisons += 1
            if not items[index] < items[parent]:
                break
            items[index], items[parent] = items[parent], items[index]
            index = parent

    def pop(self) -> int:
        """Removes and returns the smallest vertex index (heap not empty)."""
        self.pops += 1
        items = self.items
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
                if right < count:
                    self.comparisons += 1
                    if items[right] < items[left]:
                        best = right
                self.comparisons += 1
                if not items[best] < items[index]:
                    break
                items[index], items[best] = items[best], items[index]
                index = best
        return top


class DagGraph:
    """Directed weighted graph with deterministic Kahn ordering and DP counters."""

    def __init__(self) -> None:
        self.vertices: List[Vertex] = []
        self.edge_count = 0

        # Cumulative counters (kept across ``clear``).
        self.adds = 0
        self.topo_runs = 0
        self.schedule_runs = 0
        self.critical_runs = 0
        self.heap_pushes = 0
        self.heap_pops = 0
        self.comparisons = 0
        self.edges_examined = 0

        # Results of the most recent run (reset by ``clear``).
        self.last_duration: Optional[int] = None
        self.last_order: Optional[List[str]] = None
        self.last_critical_path: Optional[List[str]] = None

    # -- size ---------------------------------------------------------------

    @property
    def vertex_count(self) -> int:
        return len(self.vertices)

    # -- vertex lookup ------------------------------------------------------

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
            raise DagError(f"vertex '{name}' does not exist.")
        return index

    # -- mutation -----------------------------------------------------------

    def add_vertex(self, name: str) -> None:
        """Adds an isolated vertex; an existing name is a runtime error."""
        index, found = self._find_vertex(name)
        if found:
            raise DagError(f"vertex '{name}' already exists.")
        self.vertices.insert(index, Vertex(name))
        self.adds += 1

    def add_edge(self, from_name: str, to_name: str, weight: int) -> None:
        """Adds an arc ``from_name -> to_name``; both vertices must exist.

        Self-loops are rejected and parallel edges are kept in insertion
        order. The first endpoint is checked first, then the second, then the
        self-loop rule.
        """
        from_index = self._require_vertex(from_name)
        to_index = self._require_vertex(to_name)
        if from_index == to_index:
            raise DagError(f"self-loop on '{from_name}' is not allowed.")
        self.vertices[from_index].edges.append((to_name, weight))
        self.edge_count += 1
        self.adds += 1

    def clear(self) -> None:
        """Drops vertices, edges and last-run results; counters stay."""
        self.vertices = []
        self.edge_count = 0
        self.last_duration = None
        self.last_order = None
        self.last_critical_path = None

    # -- queries ------------------------------------------------------------

    def query_vertices(self) -> int:
        """``vertices`` command: vertex count."""
        return len(self.vertices)

    def query_edges(self) -> int:
        """``edges`` command: edge count (parallel edges counted)."""
        return self.edge_count

    def query_empty(self) -> bool:
        """``empty`` command: whether there are no vertices."""
        return len(self.vertices) == 0

    def dump_lines(self) -> List[str]:
        """One line per vertex in code-point order: ``name: [n(w), ...]``."""
        lines: List[str] = []
        for vertex in self.vertices:
            edges = ", ".join(f"{neighbor}({weight})" for neighbor, weight in vertex.edges)
            lines.append(f"{vertex.name}: [{edges}]")
        return lines

    # -- Kahn's algorithm ---------------------------------------------------

    def _kahn(self) -> Tuple[List[int], List[int]]:
        """Runs Kahn's algorithm with the hand-written binary min-heap.

        Returns ``(order, original_in_degree)``. The in-degree array is built
        by scanning every adjacency list once (every entry counted in
        ``edgesExamined``) and then mutated as vertices are emitted (every
        outgoing edge of an emitted vertex counted in ``edgesExamined``).
        Heap pushes, pops and comparisons are added to the graph counters in
        a ``finally`` block, so they show up even when a cycle stops the run.

        Raises :class:`DagError` with the remaining vertices (in code-point
        order) when fewer than ``|V|`` vertices are emitted.
        """
        count = len(self.vertices)
        in_degree = [0] * count
        original = [0] * count
        for u in range(count):
            for neighbor, _weight in self.vertices[u].edges:
                v, _ = self._find_vertex(neighbor)
                in_degree[v] += 1
                original[v] += 1
                self.edges_examined += 1

        heap = MinHeap()
        try:
            for v in range(count):
                if in_degree[v] == 0:
                    heap.push(v)
            order: List[int] = []
            while not heap.is_empty():
                u = heap.pop()
                order.append(u)
                for neighbor, _weight in self.vertices[u].edges:
                    v, _ = self._find_vertex(neighbor)
                    self.edges_examined += 1
                    in_degree[v] -= 1
                    if in_degree[v] == 0:
                        heap.push(v)
        finally:
            self.heap_pushes += heap.pushes
            self.heap_pops += heap.pops
            self.comparisons += heap.comparisons

        if len(order) < count:
            remaining = [
                self.vertices[v].name for v in range(count) if in_degree[v] > 0
            ]
            raise DagError("cycle detected: [" + ", ".join(remaining) + "].")
        return order, original

    # -- topological order / schedule / critical path ------------------------

    def toposort(self) -> str:
        """Runs Kahn's algorithm and returns the order as ``[a, b, c]``."""
        self.topo_runs += 1
        order, _ = self._kahn()
        names = [self.vertices[v].name for v in order]
        self.last_order = names
        return format_names(names)

    def _scheduled(
        self,
    ) -> Tuple[
        List[int],
        List[int],
        List[int],
        List[int],
        List[int],
        int,
    ]:
        """Runs Kahn plus the forward and backward passes.

        Returns ``(order, in_degree, earliest, latest, slack, duration)``.
        """
        order, original = self._kahn()
        count = len(self.vertices)

        earliest = [0] * count
        for u in order:
            base = earliest[u]
            u_name = self.vertices[u].name
            for neighbor, weight in self.vertices[u].edges:
                self.edges_examined += 1
                if base > MAX_WEIGHT - weight:
                    raise DagError(
                        f"earliest time overflow on edge '{u_name}' -> '{neighbor}'."
                    )
                candidate = base + weight
                v, _ = self._find_vertex(neighbor)
                if candidate > earliest[v]:
                    earliest[v] = candidate

        duration = 0
        for v in range(count):
            if earliest[v] > duration:
                duration = earliest[v]

        latest = [duration] * count
        for u in reversed(order):
            current = latest[u]
            for neighbor, weight in self.vertices[u].edges:
                self.edges_examined += 1
                v, _ = self._find_vertex(neighbor)
                candidate = latest[v] - weight
                if candidate < current:
                    current = candidate
            latest[u] = current

        slack = [latest[v] - earliest[v] for v in range(count)]
        return order, original, earliest, latest, slack, duration

    def schedule(self) -> List[str]:
        """Per-vertex earliest, latest and slack in topological order."""
        self.schedule_runs += 1
        order, _original, earliest, latest, slack, duration = self._scheduled()
        self.last_duration = duration
        self.last_order = [self.vertices[v].name for v in order]
        lines: List[str] = []
        for v in order:
            lines.append(
                f"{self.vertices[v].name}: earliest={earliest[v]}, "
                f"latest={latest[v]}, slack={slack[v]}"
            )
        return lines

    def critical_path(self) -> str:
        """The deterministic critical path as ``[a, b, c] = D``."""
        self.critical_runs += 1
        order, in_degree, earliest, _latest, slack, duration = self._scheduled()
        self.last_duration = duration
        self.last_order = [self.vertices[v].name for v in order]

        count = len(self.vertices)
        path: List[int] = []
        start = -1
        for v in range(count):
            if in_degree[v] == 0 and slack[v] == 0:
                start = v
                break
        if start >= 0:
            path.append(start)
            current = start
            while True:
                best = -1
                for neighbor, weight in self.vertices[current].edges:
                    self.edges_examined += 1
                    v, _ = self._find_vertex(neighbor)
                    if slack[v] == 0 and earliest[current] + weight == earliest[v]:
                        if best < 0 or v < best:
                            best = v
                if best < 0:
                    break
                path.append(best)
                current = best

        names = [self.vertices[v].name for v in path]
        self.last_critical_path = names
        return format_names(names) + " = " + str(duration)
