"""Executing a parsed script against an edit-distance solver.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (DP table too large, table output too large) raises
:class:`ScriptError` at the position of the failing command, and the partial
output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .editdistance import EditDistance
from .errors import EditError, ScriptError
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    operations: int
    runs: int
    dp_cells: int
    comparisons: int
    matches: int
    substitutions: int
    deletions: int
    insertions: int
    last_distance: Optional[int]
    len_a: int
    len_b: int
    output: str


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh solver and returns outputs and statistics."""
    solver = EditDistance()
    lines: List[str] = []
    operations = 0

    for op in ops:
        kind = op.kind
        try:
            if kind == "setA":
                solver.set_a(op.args[0] if op.args else None)
            elif kind == "setB":
                solver.set_b(op.args[0] if op.args else None)
            elif kind == "clearA":
                solver.clear_a()
            elif kind == "clearB":
                solver.clear_b()
            elif kind == "costs":
                solver.set_costs(op.ins, op.dele, op.sub)
            elif kind == "distance":
                lines.append(solver.distance())
            elif kind == "align":
                lines.extend(solver.align())
            elif kind == "ops":
                lines.extend(solver.ops_lines())
            elif kind == "table":
                lines.extend(solver.table())
            elif kind == "dump":
                lines.extend(solver.dump_lines())
            elif kind == "clear":
                solver.clear()
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except EditError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        operations=operations,
        runs=solver.runs,
        dp_cells=solver.dp_cells,
        comparisons=solver.comparisons,
        matches=solver.matches,
        substitutions=solver.substitutions,
        deletions=solver.deletions,
        insertions=solver.insertions,
        last_distance=solver.last_distance,
        len_a=solver.len_a,
        len_b=solver.len_b,
        output=output,
    )
