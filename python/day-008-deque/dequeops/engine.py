"""Executing a parsed script against a deque backend.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (underflow, capacity limit, out-of-range index)
raises :class:`ScriptError` at the position of the failing command, and the
partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .backends import make_deque
from .errors import DequeError, ScriptError
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    backend: str
    capacity: Optional[int]
    limit: Optional[int]
    size: int
    peak_size: int
    operations: int
    pushes: int
    pops: int
    reallocations: int
    nodes: Optional[int]
    contents: List[str]
    output: str


def format_contents(values: Sequence[str]) -> str:
    """Formats values as ``[a, b, c]`` (``[]`` when empty)."""
    return "[" + ", ".join(values) + "]"


def execute(ops: Sequence[Op], backend: str, limit: Optional[int] = None) -> RunResult:
    """Runs *ops* on a fresh deque and returns its outputs and statistics."""
    deque = make_deque(backend, limit)
    lines: List[str] = []
    operations = 0
    pushes = 0
    pops = 0
    peak_size = 0

    for op in ops:
        try:
            if op.kind == "push_front":
                deque.push_front(op.value if op.value is not None else "")
                pushes += 1
            elif op.kind == "push_back":
                deque.push_back(op.value if op.value is not None else "")
                pushes += 1
            elif op.kind == "pop_front":
                lines.append(deque.pop_front())
                pops += 1
            elif op.kind == "pop_back":
                lines.append(deque.pop_back())
                pops += 1
            elif op.kind == "peek_front":
                lines.append(deque.peek_front())
            elif op.kind == "peek_back":
                lines.append(deque.peek_back())
            elif op.kind == "get":
                lines.append(deque.get(op.index if op.index is not None else 0))
            elif op.kind == "size":
                lines.append(str(deque.size))
            elif op.kind == "empty":
                lines.append("true" if deque.is_empty() else "false")
            elif op.kind == "clear":
                deque.clear()
            elif op.kind == "dump":
                lines.append(format_contents(deque.values()))
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{op.kind}'.")
        except DequeError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if deque.size > peak_size:
            peak_size = deque.size

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        backend=deque.backend_name,
        capacity=deque.capacity,
        limit=deque.limit,
        size=deque.size,
        peak_size=peak_size,
        operations=operations,
        pushes=pushes,
        pops=pops,
        reallocations=deque.reallocations,
        nodes=deque.nodes,
        contents=deque.values(),
        output=output,
    )
