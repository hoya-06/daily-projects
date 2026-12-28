"""Executing a parsed script against a knapsack catalog.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (duplicate item, missing item, DP table too large,
table output too large, value overflow) raises :class:`ScriptError` at the
position of the failing command, and the partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import KnapError, ScriptError
from .knapsack import Knapsack
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    items: int
    peak_items: int
    operations: int
    adds: int
    removes: int
    solves: int
    dp_cells: int
    transitions: int
    comparisons: int
    last_capacity: Optional[int]
    last_value: Optional[int]
    last_weight: Optional[int]
    last_chosen: Optional[List[str]]
    output: str


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh catalog and returns outputs and statistics."""
    knapsack = Knapsack()
    lines: List[str] = []
    operations = 0
    peak_items = 0

    for op in ops:
        kind = op.kind
        args = op.args
        try:
            if kind == "add":
                knapsack.add(args[0], op.weight, op.value)
            elif kind == "remove":
                knapsack.remove(args[0])
            elif kind == "solve":
                lines.append(knapsack.solve(op.capacity))
            elif kind == "table":
                lines.extend(knapsack.table(op.capacity))
            elif kind == "items":
                lines.append(knapsack.query_items())
            elif kind == "size":
                lines.append(str(knapsack.query_size()))
            elif kind == "empty":
                lines.append("true" if knapsack.query_empty() else "false")
            elif kind == "dump":
                lines.extend(knapsack.dump_lines())
            elif kind == "clear":
                knapsack.clear()
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except KnapError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if knapsack.item_count > peak_items:
            peak_items = knapsack.item_count

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        items=knapsack.item_count,
        peak_items=peak_items,
        operations=operations,
        adds=knapsack.adds,
        removes=knapsack.removes,
        solves=knapsack.solves,
        dp_cells=knapsack.dp_cells,
        transitions=knapsack.transitions,
        comparisons=knapsack.comparisons,
        last_capacity=knapsack.last_capacity,
        last_value=knapsack.last_value,
        last_weight=knapsack.last_weight,
        last_chosen=knapsack.last_chosen,
        output=output,
    )
