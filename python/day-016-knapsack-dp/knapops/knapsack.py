"""A 0/1 knapsack solver with a full bottom-up 2-D DP table.

The item catalog is a **sorted array of items** kept ascending by name in
Unicode code-point order, so an item's **index** is its rank in code-point
order. There is no hash map, no library sort and no library solver:

* ``add NAME WEIGHT VALUE`` inserts an item at its sorted position. Names
  must be unique (``item 'NAME' already exists.``), weights and values are
  non-negative int64 integers validated by the parser.
* ``remove NAME`` deletes an item and closes the gap (``item 'NAME' does not
  exist.`` when absent).
* ``solve CAPACITY`` builds the **full 2-D DP table** ``dp[i][c]`` for
  ``0 <= i <= n`` and ``0 <= c <= W`` explicitly in memory — bottom-up rows,
  no recursion and no memoization — where ``dp[i][c]`` is the largest total
  value achievable with the first ``i`` items (in code-point order) and a
  capacity of ``c``::

      dp[0][c] = 0
      dp[i][c] = max(dp[i-1][c], dp[i-1][c - w_i] + v_i)   (c >= w_i)
      dp[i][c] = dp[i-1][c]                                 (c <  w_i)

  Each ``dp[i-1][c - w_i] + v_i`` is **checked 64-bit addition**: a sum
  above ``9223372036854775807`` stops the run with
  ``value overflow on item 'NAME' at capacity C.`` The table is capped at
  ``4,000,000`` cells (``(n+1) * (W+1)``); a larger table stops the run with
  ``DP table needs R x C = N cells, exceeding the 4000000-cell limit.``
* **Reconstruction** backtracks from ``(n, W)``. The tie-break is
  **prefer-skip**: when ``dp[i][c] == dp[i-1][c]`` item ``i`` is skipped, so
  an item is taken only when it strictly raises the optimum over the items
  before it. The chosen names are printed in code-point order, the used
  weight is the sum of the chosen weights (``W`` minus the remaining
  capacity left by the backtrack):

      [a, c] = 15 (weight=7/10)

  An empty subset prints ``[] = 0 (weight=0/10)``.
* ``table CAPACITY`` runs the same solve (it counts as a solve and updates
  the ``last*`` fields) and prints the DP table rows instead of the summary
  line::

      0: 0 0 0 0 0
      1(a): 0 0 3 3 3
      2(b): 0 0 3 5 5

  Row ``0`` is the base row of zeros; row ``i`` is labelled ``i(NAME):`` and
  holds ``dp[i][0] .. dp[i][W]`` separated by single spaces. Because the
  printed table is human-readable output, it is limited to ``2000`` cells:
  ``table output is limited to 2000 cells (this table needs N).``

Counters (cumulative across ``clear``):

* ``adds``, ``removes`` — successful ``add`` and ``remove`` commands;
* ``solves`` — number of completed ``solve`` / ``table`` runs;
* ``dpCells`` — total cells of every allocated table, base row included
  (``(n+1) * (W+1)`` per solve);
* ``transitions`` — total DP cells written in rows ``1..n``
  (``n * (W+1)`` per solve);
* ``comparisons`` — total take-vs-skip comparisons in the fill: one for each
  cell where ``c >= w_i`` (``max(0, W - w_i + 1)`` per item, per solve).
  Backtracking and table printing add nothing.

``lastCapacity``, ``lastValue``, ``lastWeight`` and ``lastChosen`` belong to
the most recent completed solve and are reset by ``clear``. A run that fails
with a runtime error increments no solver counter.
"""

from __future__ import annotations

from typing import List, Optional, Sequence, Tuple

from .errors import KnapError

#: Largest weight or value: 2^63 - 1.
MAX_VALUE = 9223372036854775807

#: Largest capacity accepted by ``solve`` and ``table``.
MAX_CAPACITY = 1000000

#: Largest DP table allocated, in cells: (n+1) * (W+1) must not exceed this.
MAX_CELLS = 4000000

#: Largest DP table printed by ``table``, in cells.
MAX_TABLE_CELLS = 2000


def format_names(names: Sequence[str]) -> str:
    """Formats item names as ``[a, b]`` (``[]`` when empty)."""
    return "[" + ", ".join(names) + "]"


def format_item(item: "Item") -> str:
    """Formats one item as ``name(w=W, v=V)``."""
    return f"{item.name}(w={item.weight}, v={item.value})"


class Item:
    """One knapsack item: a unique name, a non-negative weight and value."""

    __slots__ = ("name", "weight", "value")

    def __init__(self, name: str, weight: int, value: int) -> None:
        self.name = name
        self.weight = weight
        self.value = value


class Knapsack:
    """0/1 knapsack catalog with a full 2-D DP table and deterministic backtrack."""

    def __init__(self) -> None:
        self.items: List[Item] = []

        # Cumulative counters (kept across ``clear``).
        self.adds = 0
        self.removes = 0
        self.solves = 0
        self.dp_cells = 0
        self.transitions = 0
        self.comparisons = 0

        # Results of the most recent completed solve (reset by ``clear``).
        self.last_capacity: Optional[int] = None
        self.last_value: Optional[int] = None
        self.last_weight: Optional[int] = None
        self.last_chosen: Optional[List[str]] = None

    # -- size ---------------------------------------------------------------

    @property
    def item_count(self) -> int:
        return len(self.items)

    # -- item lookup --------------------------------------------------------

    def _find_item(self, name: str) -> Tuple[int, bool]:
        """Returns ``(index, found)``; index is where a new item belongs."""
        items = self.items
        low = 0
        high = len(items)
        while low < high:
            middle = (low + high) // 2
            if items[middle].name < name:
                low = middle + 1
            else:
                high = middle
        if low < len(items) and items[low].name == name:
            return low, True
        return low, False

    # -- mutation -----------------------------------------------------------

    def add(self, name: str, weight: int, value: int) -> None:
        """Adds an item at its code-point position; a duplicate name is an error."""
        index, found = self._find_item(name)
        if found:
            raise KnapError(f"item '{name}' already exists.")
        self.items.insert(index, Item(name, weight, value))
        self.adds += 1

    def remove(self, name: str) -> None:
        """Removes an item; a missing name is an error."""
        index, found = self._find_item(name)
        if not found:
            raise KnapError(f"item '{name}' does not exist.")
        del self.items[index]
        self.removes += 1

    def clear(self) -> None:
        """Drops items and last-solve results; cumulative counters stay."""
        self.items = []
        self.last_capacity = None
        self.last_value = None
        self.last_weight = None
        self.last_chosen = None

    # -- queries ------------------------------------------------------------

    def query_items(self) -> str:
        """``items`` command: ``[a(w=2, v=3), b(w=1, v=5)]`` in code-point order."""
        return "[" + ", ".join(format_item(item) for item in self.items) + "]"

    def query_size(self) -> int:
        """``size`` command: number of items."""
        return len(self.items)

    def query_empty(self) -> bool:
        """``empty`` command: whether the catalog has no items."""
        return len(self.items) == 0

    def dump_lines(self) -> List[str]:
        """One line per item in code-point order: ``1: a (w=2, v=3)``."""
        lines: List[str] = []
        for index, item in enumerate(self.items, start=1):
            lines.append(f"{index}: {item.name} (w={item.weight}, v={item.value})")
        return lines

    # -- dynamic programming ------------------------------------------------

    @staticmethod
    def _table_shape(count: int, capacity: int) -> Tuple[int, int, int]:
        """Returns ``(rows, cols, cells)`` for *count* items and *capacity*."""
        rows = count + 1
        cols = capacity + 1
        cells = rows * cols
        return rows, cols, cells

    def _check_cell_cap(self, rows: int, cols: int, cells: int) -> None:
        if cells > MAX_CELLS:
            raise KnapError(
                f"DP table needs {rows} x {cols} = {cells} cells, "
                f"exceeding the {MAX_CELLS}-cell limit."
            )

    def _build_table(self, capacity: int) -> List[List[int]]:
        """Fills and returns the full 2-D DP table (rows ``0..n``, cols ``0..W``).

        Counters are added only after the table is built successfully, so an
        overflow or allocation failure leaves no partial counts behind.
        Checks the 4,000,000-cell cap before allocating.
        """
        count = len(self.items)
        rows, cols, cells = self._table_shape(count, capacity)
        self._check_cell_cap(rows, cols, cells)

        dp: List[List[int]] = [[0] * cols for _ in range(rows)]
        comparisons = 0
        for i in range(1, rows):
            item = self.items[i - 1]
            name = item.name
            weight = item.weight
            value = item.value
            previous = dp[i - 1]
            current = dp[i]
            for c in range(cols):
                skip = previous[c]
                if weight <= c:
                    base = previous[c - weight]
                    if base > MAX_VALUE - value:
                        raise KnapError(
                            f"value overflow on item '{name}' at capacity {c}."
                        )
                    comparisons += 1
                    take = base + value
                    current[c] = take if take > skip else skip
                else:
                    current[c] = skip

        self.solves += 1
        self.dp_cells += cells
        self.transitions += count * cols
        self.comparisons += comparisons
        return dp

    def _reconstruct(
        self, dp: List[List[int]], capacity: int
    ) -> Tuple[List[str], int, int]:
        """Backtracks from ``(n, W)`` with the prefer-skip tie-break.

        Returns ``(chosen names in code-point order, used weight, optimal value)``.
        """
        count = len(self.items)
        i = count
        remaining = capacity
        chosen: List[int] = []
        while i > 0:
            if dp[i][remaining] == dp[i - 1][remaining]:
                # Prefer skipping item i when skipping already achieves the optimum.
                i -= 1
            else:
                item = self.items[i - 1]
                chosen.append(i - 1)
                remaining -= item.weight
                i -= 1
        chosen.reverse()
        names = [self.items[index].name for index in chosen]
        used = capacity - remaining
        value = dp[count][capacity]
        return names, used, value

    def _record_last(
        self, capacity: int, value: int, used: int, names: List[str]
    ) -> None:
        self.last_capacity = capacity
        self.last_value = value
        self.last_weight = used
        self.last_chosen = names

    def solve(self, capacity: int) -> str:
        """Builds the DP table and returns ``[a, c] = V (weight=U/CAPACITY)``."""
        dp = self._build_table(capacity)
        names, used, value = self._reconstruct(dp, capacity)
        self._record_last(capacity, value, used, names)
        return f"{format_names(names)} = {value} (weight={used}/{capacity})"

    def table(self, capacity: int) -> List[str]:
        """Solves and returns the compact DP table rows.

        The general 4,000,000-cell cap is checked first (same message as
        ``solve``), then the 2000-cell limit on printed tables.
        """
        count = len(self.items)
        rows, cols, cells = self._table_shape(count, capacity)
        self._check_cell_cap(rows, cols, cells)
        if cells > MAX_TABLE_CELLS:
            raise KnapError(
                f"table output is limited to {MAX_TABLE_CELLS} cells "
                f"(this table needs {cells})."
            )
        dp = self._build_table(capacity)
        names, used, value = self._reconstruct(dp, capacity)
        self._record_last(capacity, value, used, names)

        lines: List[str] = []
        for i in range(rows):
            values = " ".join(str(cell) for cell in dp[i])
            if i == 0:
                lines.append(f"0: {values}")
            else:
                lines.append(f"{i}({self.items[i - 1].name}): {values}")
        return lines
