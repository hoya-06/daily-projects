"""Executing a parsed script against a Sudoku solver.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (duplicate given, conflicting given, missing given)
raises :class:`ScriptError` at the position of the failing command, and the
partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import ScriptError, SolverError
from .script import Op
from .solver import Sudoku, format_solution


@dataclass
class RunResult:
    """Everything a finished run reports."""

    operations: int
    solves: int
    counts: int
    nodes_visited: int
    placements: int
    backtracks: int
    constraint_checks: int
    solutions_found: int
    given_count: int
    empty_cells: int
    last_solution: Optional[str]
    output: str


def format_candidates(digits: Sequence[int]) -> str:
    """Formats candidate digits as ``[1, 3, 7]`` or ``[]``."""
    return "[" + ", ".join(str(digit) for digit in digits) + "]"


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh solver and returns outputs and statistics."""
    solver = Sudoku()
    lines: List[str] = []
    operations = 0

    for op in ops:
        kind = op.kind
        try:
            if kind == "set":
                solver.set_cell(op.row, op.col, op.value)
            elif kind == "unset":
                solver.unset_cell(op.row, op.col)
            elif kind == "puzzle":
                solver.load_puzzle(op.puzzle if op.puzzle is not None else [])
            elif kind == "candidates":
                lines.append(format_candidates(solver.candidates(op.row, op.col)))
            elif kind == "solve":
                lines.extend(solver.solve())
            elif kind == "count":
                lines.extend(solver.count(op.number))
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
        nodes_visited=solver.nodes_visited,
        placements=solver.placements,
        backtracks=solver.backtracks,
        constraint_checks=solver.constraint_checks,
        solutions_found=solver.solutions_found,
        given_count=solver.given_count,
        empty_cells=solver.empty_cells,
        last_solution=solver.last_solution,
        output=output,
    )
