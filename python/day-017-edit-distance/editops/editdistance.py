"""Levenshtein edit distance with a full bottom-up 2-D DP table.

The two sequences **A** (source) and **B** (target) are sequences of
Unicode code points. ``costs INS DEL SUB`` sets three non-negative integer
costs (default ``1 1 1``; each at most 1000000000). For ``m = len(A)`` and
``n = len(B)`` the **full 2-D DP table** ``dp[i][j]`` for ``0 <= i <= m`` and
``0 <= j <= n`` is built explicitly in memory — bottom-up rows, no recursion
and no memoization — where ``dp[i][j]`` is the smallest total cost of turning
the first ``i`` code points of A into the first ``j`` code points of B::

    dp[0][0] = 0
    dp[i][0] = i * DEL
    dp[0][j] = j * INS
    dp[i][j] = min(dp[i-1][j-1] + (0 if A[i-1] == B[j-1] else SUB),
                   dp[i-1][j]   + DEL,
                   dp[i][j-1]   + INS)

The table is capped at **4,000,000 cells** (``(m+1) * (n+1)``); a larger table
stops the run with
``DP table needs R x C = N cells, exceeding the 4000000-cell limit.``
Because a cost is at most 1000000000 and a table holds at most 4000000 cells
(so ``m + n`` is at most about 4000000), every distance fits comfortably in
a signed 64-bit integer (about 4 * 10^15 versus 9.2 * 10^18), so no checked
addition is needed.

**Reconstruction** backtracks from ``(m, n)`` to ``(0, 0)`` with a
deterministic tie-break order at every cell:

1. **diagonal** (keep when ``A[i-1] == B[j-1]``, replace otherwise) if
   ``dp[i][j] == dp[i-1][j-1] + (0 or SUB)``;
2. otherwise **delete** from the source (``dp[i][j] == dp[i-1][j] + DEL``);
3. otherwise **insert** into the target (``dp[i][j] == dp[i][j-1] + INS``).

The collected steps are reversed into forward order, one step per alignment
column: ``keep c``, ``replace a->b``, ``delete a`` or ``insert b``. The
alignment is rendered by ``align`` as three rows joined with single spaces::

    source: k i t t e n -
    symbol: | | | * * * >
    target: s i t t i n g

with ``|`` for keep, ``*`` for replace, ``<`` for delete, ``>`` for insert
and ``-`` for a gap. An alignment with no columns (both sequences empty)
prints ``source:``, ``symbol:`` and ``target:`` with nothing after the colon.

``ops`` prints one line per alignment column, numbered from 1::

    1: replace k->s
    2: keep i
    ...
    7: insert g

``table`` prints the DP table rows, limited to **2000 cells**
(``table output is limited to 2000 cells (this table needs N).``)::

    0: 0 1 2 3
    1(k): 1 1 1 2
    2(i): 2 2 1 1

``dump`` prints the current state read-only: the code points of A and B
separated by single spaces (just ``A:`` / ``B:`` when empty) and the three
costs in INS DEL SUB order.

Every completed DP command (``distance``, ``align``, ``ops``, ``table``) is
one **run** and backtracks the script, so the cumulative counters ``runs``,
``dpCells`` (sum of ``(m+1) * (n+1)``), ``comparisons`` (one character
equality test per interior cell, ``m * n`` per run; backtracking adds
nothing), ``matches``, ``substitutions``, ``deletions`` and ``insertions``
(step totals over all completed runs) grow together. ``lastDistance`` is the
distance of the most recent completed run and is reset by ``clear``.
``clear`` drops both sequences and the last result and restores the default
costs ``1 1 1``, while the cumulative counters stay. A run that fails (table
cap, printed-table limit) increments no counter.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Tuple

from .errors import EditError

#: Largest insertion, deletion or substitution cost accepted by ``costs``.
MAX_COST = 1000000000

#: Largest DP table allocated, in cells: (m+1) * (n+1) must not exceed this.
MAX_CELLS = 4000000

#: Largest DP table printed by ``table``, in cells.
MAX_TABLE_CELLS = 2000

#: Step kinds of the edit script.
KEEP = "keep"
REPLACE = "replace"
DELETE = "delete"
INSERT = "insert"

#: Symbol shown in the middle row of ``align`` for each step kind.
SYMBOLS = {
    KEEP: "|",
    REPLACE: "*",
    DELETE: "<",
    INSERT: ">",
}


@dataclass(frozen=True)
class Step:
    """One alignment column of the edit script.

    ``source`` is the code point taken from A (``None`` for an insertion) and
    ``target`` the code point taken from B (``None`` for a deletion).
    """

    kind: str
    source: Optional[str]
    target: Optional[str]


def format_row(label: str, tokens: List[str]) -> str:
    """Formats ``label: t1 t2 ...``; an empty row prints just ``label:``."""
    if not tokens:
        return f"{label}:"
    return f"{label}: " + " ".join(tokens)


class EditDistance:
    """Levenshtein solver with a full 2-D DP table and deterministic backtrack."""

    def __init__(self) -> None:
        # Current state.
        self.a = ""
        self.b = ""
        self.ins_cost = 1
        self.del_cost = 1
        self.sub_cost = 1

        # Cumulative counters (kept across ``clear``).
        self.runs = 0
        self.dp_cells = 0
        self.comparisons = 0
        self.matches = 0
        self.substitutions = 0
        self.deletions = 0
        self.insertions = 0

        # Result of the most recent completed run (reset by ``clear``).
        self.last_distance: Optional[int] = None

    # -- current sequences and costs ---------------------------------------

    @property
    def len_a(self) -> int:
        """Length of A in code points (Python ``str`` length)."""
        return len(self.a)

    @property
    def len_b(self) -> int:
        """Length of B in code points (Python ``str`` length)."""
        return len(self.b)

    def set_a(self, text: Optional[str]) -> None:
        """``setA [STR]``: replaces A by the code points of *text* (or empty)."""
        self.a = "" if text is None else text

    def set_b(self, text: Optional[str]) -> None:
        """``setB [STR]``: replaces B by the code points of *text* (or empty)."""
        self.b = "" if text is None else text

    def clear_a(self) -> None:
        """``clearA``: sets A to the empty sequence."""
        self.a = ""

    def clear_b(self) -> None:
        """``clearB``: sets B to the empty sequence."""
        self.b = ""

    def set_costs(self, ins: int, dele: int, sub: int) -> None:
        """``costs INS DEL SUB``: sets the three costs."""
        self.ins_cost = ins
        self.del_cost = dele
        self.sub_cost = sub

    def clear(self) -> None:
        """Drops both sequences, last result and costs; counters stay."""
        self.a = ""
        self.b = ""
        self.ins_cost = 1
        self.del_cost = 1
        self.sub_cost = 1
        self.last_distance = None

    # -- queries ------------------------------------------------------------

    def dump_lines(self) -> List[str]:
        """``dump``: A, B and the costs in current state, read-only."""
        lines: List[str] = []
        lines.append(format_row("A", list(self.a)))
        lines.append(format_row("B", list(self.b)))
        lines.append(f"costs: {self.ins_cost} {self.del_cost} {self.sub_cost}")
        return lines

    # -- dynamic programming ------------------------------------------------

    @staticmethod
    def table_shape(len_a: int, len_b: int) -> Tuple[int, int, int]:
        """Returns ``(rows, cols, cells)`` for sequences of these lengths."""
        rows = len_a + 1
        cols = len_b + 1
        cells = rows * cols
        return rows, cols, cells

    @staticmethod
    def check_cell_cap(rows: int, cols: int, cells: int) -> None:
        """Raises :class:`EditError` when the full table would be too large."""
        if cells > MAX_CELLS:
            raise EditError(
                f"DP table needs {rows} x {cols} = {cells} cells, "
                f"exceeding the {MAX_CELLS}-cell limit."
            )

    def _build_table(self) -> Tuple[List[List[int]], int, int]:
        """Fills and returns ``(dp, m, n)`` with rows ``0..m``, cols ``0..n``.

        Checks the 4,000,000-cell cap before allocating. Counters are not
        touched here; :meth:`_record_run` adds them after a successful run.
        """
        m = len(self.a)
        n = len(self.b)
        rows, cols, cells = self.table_shape(m, n)
        self.check_cell_cap(rows, cols, cells)

        ins = self.ins_cost
        dele = self.del_cost
        sub = self.sub_cost
        a = self.a
        b = self.b

        dp: List[List[int]] = [[0] * cols for _ in range(rows)]
        row0 = dp[0]
        for j in range(1, cols):
            row0[j] = j * ins
        for i in range(1, rows):
            previous = dp[i - 1]
            current = dp[i]
            current[0] = i * dele
            ai = a[i - 1]
            for j in range(1, cols):
                diag = previous[j - 1] + (0 if ai == b[j - 1] else sub)
                up = previous[j] + dele
                left = current[j - 1] + ins
                best = diag if diag <= up else up
                if left < best:
                    best = left
                current[j] = best
        return dp, m, n

    def _backtrack(self, dp: List[List[int]], m: int, n: int) -> List[Step]:
        """Backtracks ``(m, n) -> (0, 0)`` with diagonal, delete, insert order."""
        a = self.a
        b = self.b
        ins = self.ins_cost
        dele = self.del_cost
        sub = self.sub_cost

        steps: List[Step] = []
        i = m
        j = n
        while i > 0 or j > 0:
            if i > 0 and j > 0:
                equal = a[i - 1] == b[j - 1]
                diagonal = dp[i - 1][j - 1] + (0 if equal else sub)
                if dp[i][j] == diagonal:
                    if equal:
                        steps.append(Step(KEEP, a[i - 1], b[j - 1]))
                    else:
                        steps.append(Step(REPLACE, a[i - 1], b[j - 1]))
                    i -= 1
                    j -= 1
                    continue
            if i > 0 and dp[i][j] == dp[i - 1][j] + dele:
                steps.append(Step(DELETE, a[i - 1], None))
                i -= 1
                continue
            # i == 0 or the delete candidate is not optimal: j > 0, insert.
            steps.append(Step(INSERT, None, b[j - 1]))
            j -= 1
        steps.reverse()
        return steps

    def _record_run(
        self, dp: List[List[int]], m: int, n: int, steps: List[Step]
    ) -> int:
        """Adds one completed run to the counters and returns the distance."""
        rows, cols, cells = self.table_shape(m, n)
        self.runs += 1
        self.dp_cells += cells
        self.comparisons += m * n
        for step in steps:
            if step.kind == KEEP:
                self.matches += 1
            elif step.kind == REPLACE:
                self.substitutions += 1
            elif step.kind == DELETE:
                self.deletions += 1
            else:
                self.insertions += 1
        distance = dp[m][n]
        self.last_distance = distance
        return distance

    def _run(self) -> Tuple[List[List[int]], int, int, List[Step], int]:
        """Builds the table, backtracks and records one completed run."""
        dp, m, n = self._build_table()
        steps = self._backtrack(dp, m, n)
        distance = self._record_run(dp, m, n, steps)
        return dp, m, n, steps, distance

    # -- DP commands --------------------------------------------------------

    def distance(self) -> str:
        """``distance``: builds the table and returns the distance as text."""
        _, _, _, _, distance = self._run()
        return str(distance)

    def align(self) -> List[str]:
        """``align``: returns the three aligned rows ``source``/``symbol``/``target``."""
        _, _, _, steps, _ = self._run()
        source_tokens: List[str] = []
        symbol_tokens: List[str] = []
        target_tokens: List[str] = []
        for step in steps:
            source_tokens.append("-" if step.source is None else step.source)
            symbol_tokens.append(SYMBOLS[step.kind])
            target_tokens.append("-" if step.target is None else step.target)
        return [
            format_row("source", source_tokens),
            format_row("symbol", symbol_tokens),
            format_row("target", target_tokens),
        ]

    def ops_lines(self) -> List[str]:
        """``ops``: returns one numbered edit-script line per alignment column."""
        _, _, _, steps, _ = self._run()
        lines: List[str] = []
        for index, step in enumerate(steps, start=1):
            if step.kind == KEEP:
                lines.append(f"{index}: keep {step.source}")
            elif step.kind == REPLACE:
                lines.append(f"{index}: replace {step.source}->{step.target}")
            elif step.kind == DELETE:
                lines.append(f"{index}: delete {step.source}")
            else:
                lines.append(f"{index}: insert {step.target}")
        return lines

    def table(self) -> List[str]:
        """``table``: solves and returns the compact DP table rows.

        The general 4,000,000-cell cap is checked first (same message as
        ``distance``), then the 2000-cell limit on printed tables.
        """
        m = len(self.a)
        n = len(self.b)
        rows, cols, cells = self.table_shape(m, n)
        self.check_cell_cap(rows, cols, cells)
        if cells > MAX_TABLE_CELLS:
            raise EditError(
                f"table output is limited to {MAX_TABLE_CELLS} cells "
                f"(this table needs {cells})."
            )
        dp, m, n, _, _ = self._run()

        lines: List[str] = []
        for i in range(rows):
            values = " ".join(str(cell) for cell in dp[i])
            if i == 0:
                lines.append(f"0: {values}")
            else:
                lines.append(f"{i}({self.a[i - 1]}): {values}")
        return lines
