"""Executing a parsed script against a hash table.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (a missing key, the maximum capacity) raises
:class:`ScriptError` at the position of the failing command, and the partial
output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence, Tuple

from .errors import ScriptError, TableError
from .hashing import fnv1a_64, format_hash
from .script import Op
from .tables import make_table


@dataclass
class RunResult:
    """Everything a finished run reports."""

    strategy: str
    capacity: int
    size: int
    peak_size: int
    load_thousandths: int
    operations: int
    puts: int
    overwrites: int
    deletes: int
    lookups: int
    resizes: int
    collisions: int
    probes: int
    max_chain: Optional[int]
    max_probe: Optional[int]
    tombstones: Optional[int]
    buckets_used: int
    entries: List[Tuple[str, str]]
    output: str


def format_load_factor(thousandths: int) -> str:
    """Formats a load factor given in thousandths as ``0.375``."""
    return f"{thousandths // 1000}.{thousandths % 1000:03d}"


def format_keys(entries: Sequence[Tuple[str, str]]) -> str:
    """Formats keys as ``[a, b, c]`` (``[]`` when empty)."""
    return "[" + ", ".join(key for key, _ in entries) + "]"


def format_entries(entries: Sequence[Tuple[str, str]]) -> str:
    """Formats entries as ``[a=1, b=2]`` (``[]`` when empty)."""
    return "[" + ", ".join(f"{key}={value}" for key, value in entries) + "]"


def execute(
    ops: Sequence[Op], strategy: str = "chaining", initial_capacity: Optional[int] = None
) -> RunResult:
    """Runs *ops* on a fresh hash table and returns its outputs and statistics."""
    table = make_table(strategy, initial_capacity)
    lines: List[str] = []
    operations = 0
    puts = 0
    overwrites = 0
    deletes = 0
    lookups = 0
    peak_size = 0

    for op in ops:
        try:
            if op.kind == "put":
                replaced = table.put(op.key or "", op.value or "")
                puts += 1
                if replaced:
                    overwrites += 1
            elif op.kind == "get":
                lines.append(table.get(op.key or ""))
                lookups += 1
            elif op.kind == "has":
                lines.append("true" if table.has(op.key or "") else "false")
                lookups += 1
            elif op.kind == "delete":
                table.delete(op.key or "")
                deletes += 1
            elif op.kind == "hash":
                lines.append(format_hash(fnv1a_64(op.key or "")))
            elif op.kind == "size":
                lines.append(str(table.size))
            elif op.kind == "empty":
                lines.append("true" if table.size == 0 else "false")
            elif op.kind == "clear":
                table.clear()
            elif op.kind == "keys":
                lines.append(format_keys(table.entries_sorted()))
            elif op.kind == "load":
                lines.append(format_load_factor(table.load_thousandths()))
            elif op.kind == "dump":
                lines.extend(table.dump_lines())
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{op.kind}'.")
        except TableError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if table.size > peak_size:
            peak_size = table.size

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        strategy=table.strategy_name,
        capacity=table.capacity,
        size=table.size,
        peak_size=peak_size,
        load_thousandths=table.load_thousandths(),
        operations=operations,
        puts=puts,
        overwrites=overwrites,
        deletes=deletes,
        lookups=lookups,
        resizes=table.resizes,
        collisions=table.collisions,
        probes=table.probes,
        max_chain=table.max_chain,
        max_probe=table.max_probe,
        tombstones=table.tombstones,
        buckets_used=table.buckets_used,
        entries=table.entries_sorted(),
        output=output,
    )
