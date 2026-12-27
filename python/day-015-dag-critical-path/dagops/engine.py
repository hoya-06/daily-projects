"""Executing a parsed script against a DAG.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (duplicate vertex, missing vertex, self-loop, cycle,
earliest time overflow) raises :class:`ScriptError` at the position of the
failing command, and the partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import DagError, ScriptError
from .graph import DagGraph
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    vertices: int
    peak_vertices: int
    edges: int
    peak_edges: int
    operations: int
    adds: int
    topo_runs: int
    schedule_runs: int
    critical_runs: int
    heap_pushes: int
    heap_pops: int
    comparisons: int
    edges_examined: int
    last_duration: Optional[int]
    last_order: Optional[List[str]]
    last_critical_path: Optional[List[str]]
    output: str


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh DAG and returns outputs and statistics."""
    graph = DagGraph()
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
            elif kind == "vertices":
                lines.append(str(graph.query_vertices()))
            elif kind == "edges":
                lines.append(str(graph.query_edges()))
            elif kind == "empty":
                lines.append("true" if graph.query_empty() else "false")
            elif kind == "clear":
                graph.clear()
            elif kind == "toposort":
                lines.append(graph.toposort())
            elif kind == "schedule":
                lines.extend(graph.schedule())
            elif kind == "criticalPath":
                lines.append(graph.critical_path())
            elif kind == "dump":
                lines.extend(graph.dump_lines())
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except DagError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if graph.vertex_count > peak_vertices:
            peak_vertices = graph.vertex_count
        if graph.edge_count > peak_edges:
            peak_edges = graph.edge_count

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        vertices=graph.vertex_count,
        peak_vertices=peak_vertices,
        edges=graph.edge_count,
        peak_edges=peak_edges,
        operations=operations,
        adds=graph.adds,
        topo_runs=graph.topo_runs,
        schedule_runs=graph.schedule_runs,
        critical_runs=graph.critical_runs,
        heap_pushes=graph.heap_pushes,
        heap_pops=graph.heap_pops,
        comparisons=graph.comparisons,
        edges_examined=graph.edges_examined,
        last_duration=graph.last_duration,
        last_order=graph.last_order,
        last_critical_path=graph.last_critical_path,
        output=output,
    )
