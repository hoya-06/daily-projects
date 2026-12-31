"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastSolution`` shows ``-`` until a ``solve`` finds a
  solution (and after a board change, ``clear`` or a ``solve`` with no
  solution), otherwise the column vector ``[c0, c1, ...]``.
* **JSON**: a pretty-printed object with the same fields; the absent solution
  is ``null``. Non-ASCII text stays readable; only JSON's mandatory escapes
  are used (no field holds text other than the solution vector).
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .engine import RunResult
from .solver import format_solution

#: Width of the key column in the stats report.
KEY_WIDTH = 20


def _number(value: Optional[int]) -> str:
    return "-" if value is None else str(value)


def _solution(value: Optional[List[int]]) -> str:
    return "-" if value is None else format_solution(value)


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("operations", str(result.operations)),
        ("solves", str(result.solves)),
        ("counts", str(result.counts)),
        ("lists", str(result.lists)),
        ("nodesVisited", str(result.nodes_visited)),
        ("placements", str(result.placements)),
        ("backtracks", str(result.backtracks)),
        ("constraintChecks", str(result.constraint_checks)),
        ("solutionsFound", str(result.solutions_found)),
        ("boardSize", str(result.board_size)),
        ("fixedQueens", str(result.fixed_queens)),
        ("lastSolution", _solution(result.last_solution)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_solution = (
        "null"
        if result.last_solution is None
        else format_solution(result.last_solution)
    )
    lines: List[str] = ["{"]
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "solves": {result.solves},')
    lines.append(f'  "counts": {result.counts},')
    lines.append(f'  "lists": {result.lists},')
    lines.append(f'  "nodesVisited": {result.nodes_visited},')
    lines.append(f'  "placements": {result.placements},')
    lines.append(f'  "backtracks": {result.backtracks},')
    lines.append(f'  "constraintChecks": {result.constraint_checks},')
    lines.append(f'  "solutionsFound": {result.solutions_found},')
    lines.append(f'  "boardSize": {result.board_size},')
    lines.append(f'  "fixedQueens": {result.fixed_queens},')
    lines.append(f'  "lastSolution": {last_solution}')
    lines.append("}")
    return "\n".join(lines) + "\n"
