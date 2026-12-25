"""Executing a parsed script against a graph.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (missing vertex or edge, duplicate vertex,
self-loop, unreachable target, weight sum overflow) raises
:class:`ScriptError` at the position of the failing command, and the partial
output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence, Tuple

from .errors import GraphError, ScriptError
from .graph import Graph
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    variant: str
    vertices: int
    peak_vertices: int
    edges: int
    peak_edges: int
    operations: int
    adds: int
    removes: int
    lookups: int
    traversals: int
    dijkstra_runs: int
    relaxations: int
    heap_pushes: int
    heap_pops: int
    vertex_names: List[str]
    output: str


def format_names(names: Sequence[str]) -> str:
    """Formats vertex names as ``[a, b]`` (``[]`` when empty)."""
    return "[" + ", ".join(names) + "]"


def format_neighbors(edges: Sequence[Tuple[str, int]]) -> str:
    """Formats adjacency entries as ``[u(w), v(w)]`` (``[]`` when empty)."""
    return "[" + ", ".join(f"{name}({weight})" for name, weight in edges) + "]"


def format_components(components: Sequence[Sequence[str]]) -> str:
    """Formats components as ``[[a, b], [c]]`` (``[]`` when empty)."""
    return "[" + ", ".join(format_names(members) for members in components) + "]"


def format_distances(distances: Sequence[Tuple[str, Optional[int]]]) -> str:
    """Formats distances as ``[a=0, b=3, c=inf]`` in vertex order."""
    return (
        "["
        + ", ".join(
            f"{name}={'inf' if distance is None else distance}"
            for name, distance in distances
        )
        + "]"
    )


def format_path(path: Sequence[str], total: int) -> str:
    """Formats a shortest path as ``[a, b, d] = 4``."""
    return f"{format_names(path)} = {total}"


def execute(ops: Sequence[Op], variant: str = "undirected") -> RunResult:
    """Runs *ops* on a fresh graph and returns its outputs and statistics."""
    graph = Graph(variant)
    lines: List[str] = []
    operations = 0
    peak_vertices = 0
    peak_edges = 0

    for op in ops:
        kind = op.kind
        args = op.args
        try:
            if kind == "addVertex":
                graph.add_vertex(args[0])
            elif kind == "addEdge":
                graph.add_edge(args[0], args[1], op.weight)
            elif kind == "removeEdge":
                graph.remove_edge(args[0], args[1])
            elif kind == "hasEdge":
                lines.append("true" if graph.has_edge(args[0], args[1]) else "false")
            elif kind == "neighbors":
                lines.append(format_neighbors(graph.neighbors(args[0])))
            elif kind == "degree":
                lines.append(str(graph.degree(args[0])))
            elif kind == "vertices":
                lines.append(str(graph.query_vertices()))
            elif kind == "edges":
                lines.append(str(graph.query_edges()))
            elif kind == "empty":
                lines.append("true" if graph.query_empty() else "false")
            elif kind == "clear":
                graph.clear()
            elif kind == "bfs":
                lines.append(format_names(graph.bfs(args[0])))
            elif kind == "dfs":
                lines.append(format_names(graph.dfs(args[0])))
            elif kind == "connected":
                lines.append("true" if graph.connected(args[0], args[1]) else "false")
            elif kind == "components":
                lines.append(format_components(graph.components()))
            elif kind == "distances":
                lines.append(format_distances(graph.distances(args[0])))
            elif kind == "shortestPath":
                path, total = graph.shortest_path(args[0], args[1])
                lines.append(format_path(path, total))
            elif kind == "dump":
                lines.extend(graph.dump_lines())
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except GraphError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if graph.vertex_count > peak_vertices:
            peak_vertices = graph.vertex_count
        if graph.edge_count > peak_edges:
            peak_edges = graph.edge_count

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        variant=graph.variant,
        vertices=graph.vertex_count,
        peak_vertices=peak_vertices,
        edges=graph.edge_count,
        peak_edges=peak_edges,
        operations=operations,
        adds=graph.adds,
        removes=graph.removes,
        lookups=graph.lookups,
        traversals=graph.traversals,
        dijkstra_runs=graph.dijkstra_runs,
        relaxations=graph.relaxations,
        heap_pushes=graph.heap_pushes,
        heap_pops=graph.heap_pops,
        vertex_names=graph.vertex_names(),
        output=output,
    )
