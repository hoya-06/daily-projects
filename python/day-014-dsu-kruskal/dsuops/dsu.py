"""Disjoint Set Union (union-find) and Kruskal's minimum spanning tree.

The structure is built from scratch on two integer arrays indexed by **vertex
index** — the position of a vertex in the vertex array, which grows in
insertion order (vertex ``0`` is the first vertex added)::

    parent[i]  the parent of vertex i; a root is its own parent
    size[i]    the number of vertices in the set rooted at i (meaningful at roots)

There is no hash map, no library sort and no library graph:

* **Find** (``find A``, and the internal lookups of ``same``, ``size``,
  ``union`` and ``components``) is **iterative** and compresses **every**
  visited node straight onto the root, so no recursion is needed and a long
  chain becomes flat after one lookup. ``finds`` counts every call, ``findSteps``
  counts the parent hops walked up to the root, and ``pathCompressions`` counts
  the parent links actually re-pointed to the root.
* **Union** (``union A B``) is **union by size**: the smaller set's root
  becomes a child of the larger set's root. When the two sizes are equal the
  root with the **smaller vertex index** wins (stays root), which makes the
  shape of the forest — and so every counter — fully deterministic. A union
  whose two vertices are already in the same set changes nothing and is
  counted in ``noops`` instead of ``unions``.
* **Edge records** (``edge U V W``) are kept in a list in insertion order, with
  their endpoints normalised to code-point order (``names[u] < names[v]``) so
  an edge prints as ``u-v(w)`` whatever order it was given in. Parallel edges
  are allowed and kept. Self-loops are rejected.
* **Kruskal** (``mst``) copies the recorded edges, sorts the copy with a
  hand-written **stable bottom-up iterative merge sort** keyed by
  ``(weight, min(u, v), max(u, v))`` in Unicode code-point order, and runs
  Kruskal's rule over the sorted copy with a **fresh** DSU built from
  ``parent[i] = i, size[i] = 1``. The fresh DSU is separate from the
  interactive one: ``mst`` never changes any vertex's parent or size and never
  touches ``finds``/``findSteps``/``pathCompressions``. Every edge is examined
  (``edgesExamined``); an edge joining two different sets is accepted
  (``edgesAccepted``) and its weight is added to the running total with
  **checked 64-bit addition** (an overflow above 9223372036854775807 stops the
  run with a runtime error).
* **Dump** (``dump``) is a read-only view of the arrays: for every vertex in
  index order it prints its parent, its component's size and its root, walking
  parent pointers without compressing or counting anything.

Weights are non-negative signed 64-bit integers (``0`` to ``9223372036854775807``),
validated by the parser before the script runs.
"""

from __future__ import annotations

from typing import List, Optional, Sequence

from .errors import DsuError

#: Largest weight, and largest MST total weight: 2^63 - 1.
MAX_WEIGHT = 9223372036854775807


class Edge:
    """One recorded undirected edge: two vertex indices and a weight.

    ``u`` and ``v`` satisfy ``names[u] < names[v]`` in Unicode code-point
    order, so the edge always prints as ``name(u)-name(v)(weight)``.
    """

    __slots__ = ("u", "v", "weight")

    def __init__(self, u: int, v: int, weight: int) -> None:
        self.u = u
        self.v = v
        self.weight = weight


class DisjointSetUnion:
    """Vertex sets over parent/size arrays, with recorded edges for Kruskal."""

    def __init__(self) -> None:
        self.names: List[str] = []
        self.parent: List[int] = []
        self.sizes: List[int] = []
        self.edges: List[Edge] = []
        self.component_count = 0

        # Cumulative counters (kept across ``clear``).
        self.adds = 0
        self.unions = 0
        self.noops = 0
        self.finds = 0
        self.find_steps = 0
        self.path_compressions = 0
        self.mst_runs = 0
        self.sorts = 0
        self.comparisons = 0
        self.edges_examined = 0
        self.edges_accepted = 0
        self.last_mst_weight: Optional[int] = None

    # -- size ---------------------------------------------------------------

    @property
    def vertex_count(self) -> int:
        return len(self.names)

    @property
    def edge_count(self) -> int:
        return len(self.edges)

    # -- vertex lookup ------------------------------------------------------

    def _lookup(self, name: str) -> int:
        """Index of *name*, or -1 when it is not present (linear scan)."""
        for index, existing in enumerate(self.names):
            if existing == name:
                return index
        return -1

    def _require(self, name: str) -> int:
        """Index of *name*, or raises :class:`DsuError` when it is missing."""
        index = self._lookup(name)
        if index < 0:
            raise DsuError(f"vertex '{name}' does not exist.")
        return index

    # -- operations ---------------------------------------------------------

    def add(self, name: str) -> None:
        """Adds *name* as a singleton set; a duplicate is an error."""
        if self._lookup(name) >= 0:
            raise DsuError(f"vertex '{name}' already exists.")
        self.names.append(name)
        self.parent.append(len(self.parent))
        self.sizes.append(1)
        self.adds += 1
        self.component_count += 1

    def _find(self, vertex: int) -> int:
        """Iterative find with full path compression; counted."""
        self.finds += 1
        parent = self.parent
        root = vertex
        steps = 0
        while parent[root] != root:
            root = parent[root]
            steps += 1
        self.find_steps += steps
        node = vertex
        while parent[node] != root:
            following = parent[node]
            parent[node] = root
            self.path_compressions += 1
            node = following
        return root

    def _union_roots(self, left: int, right: int) -> int:
        """Joins two roots by size (smaller index wins a tie); returns the root."""
        sizes = self.sizes
        if sizes[left] < sizes[right] or (sizes[left] == sizes[right] and right < left):
            keep, lose = right, left
        else:
            keep, lose = left, right
        self.parent[lose] = keep
        sizes[keep] += sizes[lose]
        return keep

    def union(self, first: str, second: str) -> None:
        """Merges the sets of *first* and *second* (``noops`` when already one)."""
        left = self._require(first)
        right = self._require(second)
        left_root = self._find(left)
        right_root = self._find(right)
        if left_root == right_root:
            self.noops += 1
            return
        self._union_roots(left_root, right_root)
        self.unions += 1
        self.component_count -= 1

    def find(self, name: str) -> str:
        """Canonical representative (root) name of *name*'s set."""
        return self.names[self._find(self._require(name))]

    def same(self, first: str, second: str) -> bool:
        """Whether *first* and *second* are in the same set."""
        left = self._require(first)
        right = self._require(second)
        return self._find(left) == self._find(right)

    def size_of(self, name: str) -> int:
        """Number of vertices in *name*'s set."""
        root = self._find(self._require(name))
        return self.sizes[root]

    def components(self) -> List[List[str]]:
        """Every component as names in code-point order, by its smallest name.

        Calls the counted find once per vertex in vertex-index order, so the
        path compression it does shows up in ``finds``/``findSteps``/
        ``pathCompressions``.
        """
        groups: List[List[str]] = []
        group_roots: List[int] = []
        for vertex in range(len(self.names)):
            root = self._find(vertex)
            position = -1
            for slot, existing in enumerate(group_roots):
                if existing == root:
                    position = slot
                    break
            if position < 0:
                group_roots.append(root)
                groups.append([self.names[vertex]])
            else:
                groups[position].append(self.names[vertex])
        for members in groups:
            _insertion_sort(members)
        _sort_groups(groups)
        return groups

    def add_edge(self, first: str, second: str, weight: int) -> None:
        """Records an undirected weighted edge; self-loops are an error."""
        left = self._require(first)
        right = self._require(second)
        if left == right:
            raise DsuError(f"self-loop on '{first}' is not allowed.")
        if self.names[right] < self.names[left]:
            left, right = right, left
        self.edges.append(Edge(left, right, weight))

    def mst(self) -> str:
        """Runs Kruskal over the recorded edges and returns the report line.

        The recorded edges are copied and sorted by the hand-written merge
        sort (counting one ``comparison`` per edge-key comparison); a fresh
        DSU over the current vertices accepts each edge that joins two sets.
        Returns e.g. ``[a-b(1), b-c(2)] = 3``, with
        `` (disconnected: K components)`` appended when the forest does not
        span all vertices.
        """
        self.mst_runs += 1
        self.sorts += 1
        ordered = self._merge_sort(self.edges)

        count = len(self.names)
        parent = list(range(count))
        sizes = [1] * count

        def fresh_find(vertex: int) -> int:
            root = vertex
            while parent[root] != root:
                root = parent[root]
            node = vertex
            while parent[node] != root:
                following = parent[node]
                parent[node] = root
                node = following
            return root

        total = 0
        accepted: List[Edge] = []
        for edge in ordered:
            self.edges_examined += 1
            left_root = fresh_find(edge.u)
            right_root = fresh_find(edge.v)
            if left_root == right_root:
                continue
            if total > MAX_WEIGHT - edge.weight:
                raise DsuError(
                    f"total weight overflow on edge "
                    f"'{self.names[edge.u]}-{self.names[edge.v]}'."
                )
            if (sizes[left_root] < sizes[right_root]
                    or (sizes[left_root] == sizes[right_root] and right_root < left_root)):
                keep, lose = right_root, left_root
            else:
                keep, lose = left_root, right_root
            parent[lose] = keep
            sizes[keep] += sizes[lose]
            accepted.append(edge)
            self.edges_accepted += 1
            total += edge.weight

        self.last_mst_weight = total
        parts = [
            f"{self.names[edge.u]}-{self.names[edge.v]}({edge.weight})"
            for edge in accepted
        ]
        line = "[" + ", ".join(parts) + "] = " + str(total)
        if count >= 2 and len(accepted) < count - 1:
            line += f" (disconnected: {count - len(accepted)} components)"
        return line

    def dump_lines(self) -> List[str]:
        """Read-only view of the arrays in vertex-index order (no counting)."""
        lines: List[str] = []
        parent = self.parent
        for vertex, name in enumerate(self.names):
            root = vertex
            while parent[root] != root:
                root = parent[root]
            lines.append(
                f"{name}: parent={self.names[parent[vertex]]}, "
                f"size={self.sizes[root]}, root={self.names[root]}"
            )
        return lines

    def clear(self) -> None:
        """Drops vertices, edges, DSU state and lastMstWeight; counters stay."""
        self.names = []
        self.parent = []
        self.sizes = []
        self.edges = []
        self.component_count = 0
        self.last_mst_weight = None

    # -- hand-written sort --------------------------------------------------

    def _edge_before(self, left: Edge, right: Edge) -> bool:
        """Whether edge *left* has a smaller Kruskal key than *right*."""
        if left.weight != right.weight:
            return left.weight < right.weight
        left_u = self.names[left.u]
        right_u = self.names[right.u]
        if left_u != right_u:
            return left_u < right_u
        return self.names[left.v] < self.names[right.v]

    def _merge_sort(self, edges: Sequence[Edge]) -> List[Edge]:
        """Stable bottom-up iterative merge sort of edge records.

        One ``comparison`` is counted for every edge-key comparison performed
        while merging (the test that ends a merge when one run is exhausted is
        not a key comparison). Equal keys keep their insertion order because
        the right run is taken only when it is strictly smaller.
        """
        count = len(edges)
        source: List[Edge] = list(edges)
        target: List[Edge] = [None] * count  # type: ignore[list-item]
        width = 1
        while width < count:
            start = 0
            while start < count:
                middle = min(start + width, count)
                high = min(start + 2 * width, count)
                if middle >= high:
                    index = start
                    while index < high:
                        target[index] = source[index]
                        index += 1
                else:
                    left = start
                    right = middle
                    out = start
                    while left < middle and right < high:
                        self.comparisons += 1
                        if self._edge_before(source[right], source[left]):
                            target[out] = source[right]
                            right += 1
                        else:
                            target[out] = source[left]
                            left += 1
                        out += 1
                    while left < middle:
                        target[out] = source[left]
                        left += 1
                        out += 1
                    while right < high:
                        target[out] = source[right]
                        right += 1
                        out += 1
                start += 2 * width
            source, target = target, source
            width *= 2
        return source


def _insertion_sort(names: List[str]) -> None:
    """In-place insertion sort of names in Unicode code-point order."""
    index = 1
    while index < len(names):
        value = names[index]
        position = index - 1
        while position >= 0 and names[position] > value:
            names[position + 1] = names[position]
            position -= 1
        names[position + 1] = value
        index += 1


def _sort_groups(groups: List[List[str]]) -> None:
    """In-place insertion sort of components by their smallest member."""
    index = 1
    while index < len(groups):
        value = groups[index]
        position = index - 1
        while position >= 0 and groups[position][0] > value[0]:
            groups[position + 1] = groups[position]
            position -= 1
        groups[position + 1] = value
        index += 1
