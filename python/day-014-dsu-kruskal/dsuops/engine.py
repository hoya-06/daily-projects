"""Executing a parsed script against a disjoint-set union.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (duplicate vertex, missing vertex, self-loop, total
weight overflow) raises :class:`ScriptError` at the position of the failing
command, and the partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .dsu import DisjointSetUnion
from .errors import DsuError, ScriptError
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    vertices: int
    peak_vertices: int
    edges: int
    component_count: int
    operations: int
    adds: int
    unions: int
    noops: int
    finds: int
    find_steps: int
    path_compressions: int
    mst_runs: int
    sorts: int
    comparisons: int
    edges_examined: int
    edges_accepted: int
    last_mst_weight: Optional[int]
    output: str


def format_names(names: Sequence[str]) -> str:
    """Formats names as ``[a, b]`` (``[]`` when empty)."""
    return "[" + ", ".join(names) + "]"


def format_components(components: Sequence[Sequence[str]]) -> str:
    """Formats components as ``[[a, b], [c]]`` (``[]`` when empty)."""
    return "[" + ", ".join(format_names(members) for members in components) + "]"


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh disjoint-set union and returns outputs and statistics."""
    dsu = DisjointSetUnion()
    lines: List[str] = []
    operations = 0
    peak_vertices = 0

    for op in ops:
        kind = op.kind
        args = op.args
        try:
            if kind == "add":
                dsu.add(args[0])
            elif kind == "union":
                dsu.union(args[0], args[1])
            elif kind == "find":
                lines.append(dsu.find(args[0]))
            elif kind == "same":
                lines.append("true" if dsu.same(args[0], args[1]) else "false")
            elif kind == "size":
                lines.append(str(dsu.size_of(args[0])))
            elif kind == "components":
                lines.append(format_components(dsu.components()))
            elif kind == "edge":
                dsu.add_edge(args[0], args[1], op.weight)
            elif kind == "mst":
                lines.append(dsu.mst())
            elif kind == "dump":
                lines.extend(dsu.dump_lines())
            elif kind == "clear":
                dsu.clear()
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except DsuError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if dsu.vertex_count > peak_vertices:
            peak_vertices = dsu.vertex_count

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        vertices=dsu.vertex_count,
        peak_vertices=peak_vertices,
        edges=dsu.edge_count,
        component_count=dsu.component_count,
        operations=operations,
        adds=dsu.adds,
        unions=dsu.unions,
        noops=dsu.noops,
        finds=dsu.finds,
        find_steps=dsu.find_steps,
        path_compressions=dsu.path_compressions,
        mst_runs=dsu.mst_runs,
        sorts=dsu.sorts,
        comparisons=dsu.comparisons,
        edges_examined=dsu.edges_examined,
        edges_accepted=dsu.edges_accepted,
        last_mst_weight=dsu.last_mst_weight,
        output=output,
    )
