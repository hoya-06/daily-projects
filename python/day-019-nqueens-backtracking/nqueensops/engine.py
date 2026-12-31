"""Executing a parsed script against an N-Queens solver.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (position outside the board, conflicting fixed
queen, missing fixed queen, board too large to count) raises
:class:`ScriptError` at the position of the failing command, and the partial
output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import ScriptError, SolverError
from .script import Op
from .solver import NQueens


@dataclass
class RunResult:
    """Everything a finished run reports."""

    operations: int
    solves: int
    counts: int
    lists: int
    nodes_visited: int
    placements: int
    backtracks: int
    constraint_checks: int
    solutions_found: int
    board_size: int
    fixed_queens: int
    last_solution: Optional[List[int]]
    output: str


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh solver and returns outputs and statistics."""
    solver = NQueens()
    lines: List[str] = []
    operations = 0

    for op in ops:
        kind = op.kind
        try:
            if kind == "size":
                solver.set_size(op.number)
            elif kind == "place":
                solver.place(op.row, op.col)
            elif kind == "remove":
                solver.remove(op.row, op.col)
            elif kind == "solve":
                lines.extend(solver.solve())
            elif kind == "count":
                lines.extend(solver.count())
            elif kind == "list":
                lines.extend(solver.list_solutions(op.number))
            elif kind == "dump":
                lines.extend(solver.dump_lines())
            elif kind == "clear":
                solver.clear()
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except SolverError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        operations=operations,
        solves=solver.solves,
        counts=solver.counts,
        lists=solver.lists,
        nodes_visited=solver.nodes_visited,
        placements=solver.placements,
        backtracks=solver.backtracks,
        constraint_checks=solver.constraint_checks,
        solutions_found=solver.solutions_found,
        board_size=solver.size,
        fixed_queens=solver.fixed_count,
        last_solution=solver.last_solution,
        output=output,
    )
