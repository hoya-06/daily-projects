"""Day 018 — Huffman coding over Unicode code points (Python).

A small package that reads an operation script, parses it strictly and runs
it against a Huffman coder built entirely from scratch: a sorted frequency
table (binary search, no hash map), a hand-written array-backed binary
min-heap with deterministic tie-breaking, an explicit tree with ``0``/``1``
edges, a deterministic code table in Unicode code-point order, and strict
bitstring encode/decode.

Run with ``python3 -m huffops [--stats | --json] [FILE]``.
"""

from .engine import RunResult, execute
from .errors import HuffmanError, InputError, ScriptError, UsageError
from .huffman import Huffman

__all__ = [
    "Huffman",
    "HuffmanError",
    "InputError",
    "RunResult",
    "ScriptError",
    "UsageError",
    "execute",
]
