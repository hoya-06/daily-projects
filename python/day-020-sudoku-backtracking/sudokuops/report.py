"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastSolution`` shows ``-`` until a ``solve`` finds a
  solution (and after any board change, ``clear`` or a ``solve`` with no
  solution), otherwise the compact 81-digit solution string.
* **JSON**: a pretty-printed object with the same fields; the absent solution
  is ``null``. Non-ASCII text stays readable; only JSON's mandatory escapes
  are used (no field holds text other than the solution digits).
"""

from __future__ import annotations

from typing import List, Tuple

from .engine import RunResult

#: Width of the key column in the stats report.
KEY_WIDTH = 20


def _solution(value: object) -> str:
    return "-" if value is None else str(value)


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("operations", str(result.operations)),
        ("solves", str(result.solves)),
        ("counts", str(result.counts)),
        ("nodesVisited", str(result.nodes_visited)),
        ("placements", str(result.placements)),
        ("backtracks", str(result.backtracks)),
        ("constraintChecks", str(result.constraint_checks)),
        ("solutionsFound", str(result.solutions_found)),
        ("givenCount", str(result.given_count)),
        ("emptyCells", str(result.empty_cells)),
        ("lastSolution", _solution(result.last_solution)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    last_solution = (
        "null" if result.last_solution is None else f'"{result.last_solution}"'
    )
    lines: List[str] = ["{"]
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "solves": {result.solves},')
    lines.append(f'  "counts": {result.counts},')
    lines.append(f'  "nodesVisited": {result.nodes_visited},')
    lines.append(f'  "placements": {result.placements},')
    lines.append(f'  "backtracks": {result.backtracks},')
    lines.append(f'  "constraintChecks": {result.constraint_checks},')
    lines.append(f'  "solutionsFound": {result.solutions_found},')
    lines.append(f'  "givenCount": {result.given_count},')
    lines.append(f'  "emptyCells": {result.empty_cells},')
    lines.append(f'  "lastSolution": {last_solution}')
    lines.append("}")
    return "\n".join(lines) + "\n"
