"""Greedy interval scheduling, weighted interval scheduling and merging.

Intervals are **half-open** ``[start, end)`` with integer endpoints
``0 <= start < end <= 9223372036854775807`` (non-negative int64). Because the
end is exclusive, back-to-back intervals such as ``[1, 3)`` and ``[3, 5)`` do
**not** overlap and are compatible: an interval is compatible with the
previous selected one when ``start >= previous end``. Every interval carries
a unique name, a weight (a non-negative int64, ``1`` when omitted in
``add``) and its endpoints.

The catalog is a **sorted array of intervals kept ascending by name** in
Unicode code-point order (binary search for ``add`` / ``remove``), so ``dump``
prints in code-point order and every sort starts from the same deterministic
input order. There is no library sort anywhere: every ordering is produced by
a **hand-written stable bottom-up iterative merge sort** that also counts its
key comparisons.

Merge sort
----------
A copy of the catalog is sorted in place with a bottom-up iterative merge
sort: pass widths ``1, 2, 4, ...`` while ``width < n``; each pass merges the
runs ``[left, mid)`` and ``[mid, right)`` with ``mid = min(left + width, n)``
and ``right = min(left + 2 * width, n)``. During a merge the **left** run is
taken when keys are equal (``compare(right, left) < 0`` takes the right item,
otherwise the left), which makes the sort **stable**. Every merged pair
counts one key comparison, so a pass over ``n`` items counts one comparison
per element comparison made while both runs have elements; an already
separated tail and a pass with no second run cost nothing. A sort of 0 or 1
intervals makes 0 comparisons. The counter ``comparisons`` adds the sort's
comparisons of every completed ``schedule``, ``weighted`` and ``merge``.

Two keys are used, each a total order because names are unique:

* **finish key** ``(end, start, name)`` — for ``schedule`` and ``weighted``;
* **start key** ``(start, end, name)`` — for ``merge``.

``name`` compares in Unicode code-point order.

Commands
--------
``schedule`` — unweighted greedy activity selection. Intervals are sorted by
the finish key and walked once; the first is taken, and an interval is taken
when ``start >= last_end`` (touching intervals are compatible). Prints the
chosen names in selection order (which is finish order)::

    [a, c, d] (count=3)

or ``[] (count=0)`` when there are no intervals. ``lastScheduleCount`` is
the count of the most recent ``schedule``.

``weighted`` — weighted interval scheduling by **bottom-up DP and binary
search**. Over the finish-key order (1-based indices ``1..n``),
``p[i]`` is the rightmost index ``j < i`` with ``end[j] <= start[i]`` (found
by binary search over the non-decreasing ends of ``1..i-1``; 0 when none).
The DP fills ``dp[0] = 0`` and for ``i = 1..n``::

    take = dp[p[i]] + weight[i]
    skip = dp[i-1]
    dp[i] = take if take > skip else skip

The addition of ``take`` is **checked 64-bit arithmetic**: a sum above
9223372036854775807 fails the run with
``weight overflow on interval 'NAME'.`` even if the interval would not win.
The tie-break is **prefer-skip**: on ``take == skip`` interval ``i`` is
skipped, so an interval is taken only when it strictly improves on the
optimum of the intervals before it (with equal weights this keeps the
earlier-finishing choice). The backtrack walks from ``i = n``: take ``i``
when ``dp[p[i]] + weight[i] > dp[i-1]`` and continue at ``p[i]``, otherwise
skip to ``i - 1``. Prints the chosen names in finish order with the optimal
total weight and count::

    [a, c] = 7 (count=2)

or ``[] = 0 (count=0)`` when nothing is chosen (no intervals or all weights
zero). ``lastWeightedValue`` is the optimal total weight of the most recent
``weighted``.

``merge`` — merges sorted by the start key. A running range ``[cur_start,
cur_end)`` absorbs the next interval when ``next.start <= cur_end``, so
**overlapping and touching** intervals join (``[1, 3)`` and ``[3, 5)`` merge
into ``[1, 5)``, and nested intervals vanish into their container); the end
becomes ``max(cur_end, next.end)``. Prints one merged range per line,
nothing when there are no intervals::

    [1, 5)
    [7, 9)

Counters
--------
``adds``, ``removes`` count successful ``add`` and ``remove`` commands;
``sorts`` counts the merge sorts run by ``schedule``, ``weighted`` and
``merge`` (including sorts of 0 or 1 intervals, which make no comparisons);
``comparisons`` counts their key comparisons; ``schedules``, ``weighteds``,
``merges`` count completed commands. Counters are cumulative across
``clear``. ``lastScheduleCount`` and ``lastWeightedValue`` belong to the most
recent completed command of their kind and are reset (to absent) by any
``add``, ``remove`` or ``clear``. A run that fails with a runtime error
increments no counter and leaves the state untouched.
"""

from __future__ import annotations

from typing import Callable, List, Optional, Sequence, Tuple

from .errors import SchedulerError

#: Largest endpoint or weight: 2^63 - 1.
MAX_VALUE = 9223372036854775807

#: Weight of an interval added without one.
DEFAULT_WEIGHT = 1


class Interval:
    """One named half-open interval ``[start, end)`` with a weight."""

    __slots__ = ("name", "start", "end", "weight")

    def __init__(self, name: str, start: int, end: int, weight: int) -> None:
        self.name = name
        self.start = start
        self.end = end
        self.weight = weight


def compare_finish(a: Interval, b: Interval) -> int:
    """Finish key order: ``(end, start, name)`` ascending; -1, 0 or 1."""
    if a.end != b.end:
        return -1 if a.end < b.end else 1
    if a.start != b.start:
        return -1 if a.start < b.start else 1
    if a.name != b.name:
        return -1 if a.name < b.name else 1
    return 0


def compare_start(a: Interval, b: Interval) -> int:
    """Start key order: ``(start, end, name)`` ascending; -1, 0 or 1."""
    if a.start != b.start:
        return -1 if a.start < b.start else 1
    if a.end != b.end:
        return -1 if a.end < b.end else 1
    if a.name != b.name:
        return -1 if a.name < b.name else 1
    return 0


def merge_sort(
    items: Sequence[Interval], compare: Callable[[Interval, Interval], int]
) -> Tuple[List[Interval], int]:
    """Stable bottom-up iterative merge sort; returns ``(sorted, comparisons)``.

    No library sort is used. The input order is preserved for equal keys
    (the left run wins). ``comparisons`` counts one per key comparison made
    while both runs being merged still hold an element.
    """
    count = len(items)
    source: List[Optional[Interval]] = list(items)
    target: List[Optional[Interval]] = [None] * count
    comparisons = 0
    width = 1
    while width < count:
        left = 0
        while left < count:
            mid = left + width
            if mid > count:
                mid = count
            right = left + 2 * width
            if right > count:
                right = count
            i = left
            j = mid
            k = left
            while i < mid and j < right:
                comparisons += 1
                right_item = source[j]
                left_item = source[i]
                assert right_item is not None and left_item is not None
                if compare(right_item, left_item) < 0:
                    target[k] = right_item
                    j += 1
                else:
                    target[k] = left_item
                    i += 1
                k += 1
            while i < mid:
                target[k] = source[i]
                i += 1
                k += 1
            while j < right:
                target[k] = source[j]
                j += 1
                k += 1
            left += 2 * width
        source, target = target, source
        width *= 2
    return [item for item in source if item is not None], comparisons


class IntervalScheduler:
    """Interval catalog with greedy, weighted and merge operations."""

    def __init__(self) -> None:
        # Catalog kept ascending by name in Unicode code-point order.
        self.intervals: List[Interval] = []

        # Cumulative counters (kept across ``clear``).
        self.adds = 0
        self.removes = 0
        self.sorts = 0
        self.comparisons = 0
        self.schedules = 0
        self.weighteds = 0
        self.merges = 0

        # Results of the most recent completed command of each kind.
        self.last_schedule_count: Optional[int] = None
        self.last_weighted_value: Optional[int] = None

    # -- size ---------------------------------------------------------------

    @property
    def interval_count(self) -> int:
        return len(self.intervals)

    # -- catalog lookup -----------------------------------------------------

    def _find_interval(self, name: str) -> Tuple[int, bool]:
        """Returns ``(index, found)``; index is where a new name belongs."""
        intervals = self.intervals
        low = 0
        high = len(intervals)
        while low < high:
            middle = (low + high) // 2
            if intervals[middle].name < name:
                low = middle + 1
            else:
                high = middle
        if low < len(intervals) and intervals[low].name == name:
            return low, True
        return low, False

    # -- mutation -----------------------------------------------------------

    def add(self, name: str, start: int, end: int, weight: int) -> None:
        """Adds an interval at its code-point name position."""
        index, found = self._find_interval(name)
        if found:
            raise SchedulerError(f"interval '{name}' already exists.")
        self.intervals.insert(index, Interval(name, start, end, weight))
        self.adds += 1
        self._reset_last()

    def remove(self, name: str) -> None:
        """Removes an interval by name; a missing name is an error."""
        index, found = self._find_interval(name)
        if not found:
            raise SchedulerError(f"interval '{name}' does not exist.")
        del self.intervals[index]
        self.removes += 1
        self._reset_last()

    def clear(self) -> None:
        """Drops all intervals and last results; cumulative counters stay."""
        self.intervals = []
        self._reset_last()

    def _reset_last(self) -> None:
        self.last_schedule_count = None
        self.last_weighted_value = None

    # -- queries ------------------------------------------------------------

    def dump_lines(self) -> List[str]:
        """One line per interval in name code-point order."""
        return [
            f"{item.name}: [{item.start}, {item.end}) w={item.weight}"
            for item in self.intervals
        ]

    # -- greedy activity selection ------------------------------------------

    def schedule(self) -> str:
        """``schedule``: greedy earliest-finish activity selection."""
        ordered, comparisons = merge_sort(self.intervals, compare_finish)
        chosen: List[str] = []
        have_last = False
        last_end = 0
        for item in ordered:
            if not have_last or item.start >= last_end:
                chosen.append(item.name)
                last_end = item.end
                have_last = True
        self.sorts += 1
        self.comparisons += comparisons
        self.schedules += 1
        self.last_schedule_count = len(chosen)
        return f"[{', '.join(chosen)}] (count={len(chosen)})"

    # -- weighted interval scheduling ---------------------------------------

    def weighted(self) -> str:
        """``weighted``: bottom-up DP + binary search, prefer-skip backtrack."""
        ordered, comparisons = merge_sort(self.intervals, compare_finish)
        count = len(ordered)

        # p[i] = rightmost index j < i with end[j] <= start[i], else -1.
        predecessors: List[int] = [-1] * count
        for i in range(count):
            target = ordered[i].start
            low = 0
            high = i - 1
            best = -1
            while low <= high:
                middle = (low + high) // 2
                if ordered[middle].end <= target:
                    best = middle
                    low = middle + 1
                else:
                    high = middle - 1
            predecessors[i] = best

        # dp[k] = best total weight using the first k intervals (finish order).
        dp: List[int] = [0] * (count + 1)
        for i in range(1, count + 1):
            item = ordered[i - 1]
            base = dp[predecessors[i - 1] + 1]
            if base > MAX_VALUE - item.weight:
                raise SchedulerError(
                    f"weight overflow on interval '{item.name}'."
                )
            take = base + item.weight
            skip = dp[i - 1]
            dp[i] = take if take > skip else skip

        # Backtrack with prefer-skip: take i only when it strictly improves.
        chosen: List[int] = []
        position = count
        while position > 0:
            item = ordered[position - 1]
            base = dp[predecessors[position - 1] + 1]
            take = base + item.weight
            if take > dp[position - 1]:
                chosen.append(position - 1)
                position = predecessors[position - 1] + 1
            else:
                position -= 1
        chosen.reverse()
        names = [ordered[index].name for index in chosen]
        total = dp[count]

        self.sorts += 1
        self.comparisons += comparisons
        self.weighteds += 1
        self.last_weighted_value = total
        return f"[{', '.join(names)}] = {total} (count={len(names)})"

    # -- interval merging ---------------------------------------------------

    def merge(self) -> List[str]:
        """``merge``: merges overlapping and touching intervals."""
        ordered, comparisons = merge_sort(self.intervals, compare_start)
        lines: List[str] = []
        if ordered:
            current_start = ordered[0].start
            current_end = ordered[0].end
            for item in ordered[1:]:
                if item.start <= current_end:
                    if item.end > current_end:
                        current_end = item.end
                else:
                    lines.append(f"[{current_start}, {current_end})")
                    current_start = item.start
                    current_end = item.end
            lines.append(f"[{current_start}, {current_end})")
        self.sorts += 1
        self.comparisons += comparisons
        self.merges += 1
        return lines
