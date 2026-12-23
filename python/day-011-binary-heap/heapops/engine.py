"""Executing a parsed script against a binary heap.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (empty heap, missing key) raises
:class:`ScriptError` at the position of the failing command, and the partial
output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Sequence, Tuple

from .errors import HeapError, ScriptError
from .heap import BinaryHeap, Entry, make_heap
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    variant: str
    size: int
    peak_size: int
    capacity: int
    operations: int
    pushes: int
    pops: int
    deletes: int
    builds: int
    sorts: int
    comparisons: int
    swaps: int
    sift_ups: int
    sift_downs: int
    reallocations: int
    entries: List[Tuple[str, str]]
    output: str


def format_entries(entries: Sequence[Tuple[str, str]]) -> str:
    """Formats entries as ``[k1=v1, k2=v2]`` (``[]`` when empty)."""
    return "[" + ", ".join(f"{key}={value}" for key, value in entries) + "]"


def format_entry(entry: Entry) -> str:
    """The single-line output of ``pop`` and ``peek``."""
    return entry.label()


def execute(ops: Sequence[Op], variant: str = "min") -> RunResult:
    """Runs *ops* on a fresh heap and returns its outputs and statistics."""
    heap: BinaryHeap = make_heap(variant)
    lines: List[str] = []
    operations = 0
    pushes = 0
    pops = 0
    deletes = 0
    builds = 0
    sorts = 0
    peak_size = 0

    for op in ops:
        try:
            if op.kind == "push":
                heap.push(op.key or "", op.value or "")
                pushes += 1
            elif op.kind == "pop":
                lines.append(heap.pop().label())
                pops += 1
            elif op.kind == "peek":
                lines.append(heap.peek().label())
            elif op.kind == "size":
                lines.append(str(heap.size))
            elif op.kind == "empty":
                lines.append("true" if heap.size == 0 else "false")
            elif op.kind == "clear":
                heap.clear()
            elif op.kind == "contains":
                lines.append("true" if heap.contains(op.key or "") else "false")
            elif op.kind == "delete":
                heap.delete(op.key or "")
                deletes += 1
            elif op.kind == "build":
                heap.build(op.pairs)
                builds += 1
            elif op.kind == "sort":
                lines.extend(heap.sort_lines())
                sorts += 1
            elif op.kind == "dump":
                lines.extend(heap.dump_lines())
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{op.kind}'.")
        except HeapError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if heap.size > peak_size:
            peak_size = heap.size

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        variant=heap.variant,
        size=heap.size,
        peak_size=peak_size,
        capacity=heap.capacity,
        operations=operations,
        pushes=pushes,
        pops=pops,
        deletes=deletes,
        builds=builds,
        sorts=sorts,
        comparisons=heap.comparisons,
        swaps=heap.swaps,
        sift_ups=heap.sift_ups,
        sift_downs=heap.sift_downs,
        reallocations=heap.reallocations,
        entries=heap.entries(),
        output=output,
    )
