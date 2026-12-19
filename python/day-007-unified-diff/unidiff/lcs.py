"""Line-level LCS comparison that builds the edit script.

The script is a list of single-line operations, the same shape a unified diff
prints:

* ``' '`` — the line is in both files (part of the Longest Common Subsequence);
* ``'-'`` — the line is only in the old file (deleted);
* ``'+'`` — the line is only in the new file (inserted).

The algorithm is textbook dynamic programming over suffixes: ``dp[i][j]`` is
the LCS length of ``old[i:]`` and ``new[j:]``. Walking forward then yields a
shortest edit script. When both a deletion and an insertion are optimal the
walk prefers the deletion, which is the tie-break GNU diff shows as ``-old``
followed by ``+new`` for a replaced line.

Common prefix and suffix lines are matched before the table is built. They
belong to every optimal alignment, so this changes nothing about minimality
but keeps the table small — and the table has a fixed upper bound, reported as
an input error instead of quietly eating all memory.
"""

from __future__ import annotations

from array import array
from typing import List, NamedTuple

from .errors import InputError
from .reader import Line

#: Operations of an edit script.
EQUAL = " "
DELETE = "-"
INSERT = "+"

#: Upper bound on the LCS table size, in cells (16 million × 4 bytes = 64 MB).
MAX_DP_CELLS = 16_000_000


class Op(NamedTuple):
    """One step of the edit script: its kind and the line it carries."""

    kind: str
    line: Line


def lcs_length(old: List[Line], new: List[Line]) -> int:
    """Returns the length of the longest common subsequence of *old* and *new*.

    Kept as a small public helper for tests and callers; the script builder
    uses the same recurrence in its own table.
    """
    if not old or not new:
        return 0
    width = len(new) + 1
    cells = (len(old) + 1) * width
    if cells > MAX_DP_CELLS:
        raise InputError(_too_large(cells))
    dp = array("I", [0]) * cells
    for i in range(len(old) - 1, -1, -1):
        base = i * width
        next_base = base + width
        old_line = old[i]
        for j in range(len(new) - 1, -1, -1):
            if old_line == new[j]:
                dp[base + j] = dp[next_base + j + 1] + 1
            else:
                down = dp[next_base + j]
                right = dp[base + j + 1]
                dp[base + j] = down if down >= right else right
    return dp[0]


def _too_large(cells: int) -> str:
    return (
        f"comparison needs an LCS table of {cells} cells "
        f"(limit {MAX_DP_CELLS})."
    )


def build_script(old: List[Line], new: List[Line]) -> List[Op]:
    """Builds the minimal edit script turning *old* into *new*."""
    old_count = len(old)
    new_count = len(new)

    prefix = 0
    limit = old_count if old_count < new_count else new_count
    while prefix < limit and old[prefix] == new[prefix]:
        prefix += 1

    suffix = 0
    while (
        suffix < old_count - prefix
        and suffix < new_count - prefix
        and old[old_count - 1 - suffix] == new[new_count - 1 - suffix]
    ):
        suffix += 1

    mid_old = old_count - prefix - suffix
    mid_new = new_count - prefix - suffix
    width = mid_new + 1
    cells = (mid_old + 1) * width
    if cells > MAX_DP_CELLS:
        raise InputError(_too_large(cells))

    dp = array("I", [0]) * cells
    for i in range(mid_old - 1, -1, -1):
        base = i * width
        next_base = base + width
        old_line = old[prefix + i]
        for j in range(mid_new - 1, -1, -1):
            if old_line == new[prefix + j]:
                dp[base + j] = dp[next_base + j + 1] + 1
            else:
                down = dp[next_base + j]
                right = dp[base + j + 1]
                dp[base + j] = down if down >= right else right

    ops: List[Op] = [Op(EQUAL, old[index]) for index in range(prefix)]

    i = 0
    j = 0
    while i < mid_old and j < mid_new:
        if old[prefix + i] == new[prefix + j]:
            ops.append(Op(EQUAL, old[prefix + i]))
            i += 1
            j += 1
        elif dp[(i + 1) * width + j] >= dp[i * width + j + 1]:
            ops.append(Op(DELETE, old[prefix + i]))
            i += 1
        else:
            ops.append(Op(INSERT, new[prefix + j]))
            j += 1
    while i < mid_old:
        ops.append(Op(DELETE, old[prefix + i]))
        i += 1
    while j < mid_new:
        ops.append(Op(INSERT, new[prefix + j]))
        j += 1
    for offset in range(suffix):
        ops.append(Op(EQUAL, old[old_count - suffix + offset]))
    return ops
