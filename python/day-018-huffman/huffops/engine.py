"""Executing a parsed script against a Huffman coder.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (no tree built, unknown symbol, invalid bitstring,
frequency overflow) raises :class:`ScriptError` at the position of the
failing command, and the partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import HuffmanError, ScriptError
from .huffman import Huffman
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    operations: int
    builds: int
    heap_pushes: int
    heap_pops: int
    comparisons: int
    merges: int
    encodes: int
    decodes: int
    encoded_bits: int
    decoded_chars: int
    symbol_count: int
    tree_nodes: int
    last_code_length: Optional[int]
    output: str


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh coder and returns outputs and statistics."""
    coder = Huffman()
    lines: List[str] = []
    operations = 0

    for op in ops:
        kind = op.kind
        try:
            if kind == "text":
                coder.set_text(op.args[0] if op.args else None)
            elif kind == "clearText":
                coder.clear_text()
            elif kind == "freq":
                coder.set_freq(op.symbol, op.freq)
            elif kind == "build":
                coder.build()
            elif kind == "codes":
                lines.extend(coder.codes_lines())
            elif kind == "encode":
                lines.append(coder.encode(op.args[0] if op.args else None))
            elif kind == "decode":
                lines.append(coder.decode(op.args[0] if op.args else None))
            elif kind == "tree":
                lines.extend(coder.tree_lines())
            elif kind == "dump":
                lines.extend(coder.dump_lines())
            elif kind == "clear":
                coder.clear()
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except HuffmanError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        operations=operations,
        builds=coder.builds,
        heap_pushes=coder.heap_pushes,
        heap_pops=coder.heap_pops,
        comparisons=coder.comparisons,
        merges=coder.merges,
        encodes=coder.encodes,
        decodes=coder.decodes,
        encoded_bits=coder.encoded_bits,
        decoded_chars=coder.decoded_chars,
        symbol_count=coder.symbol_count,
        tree_nodes=coder.tree_nodes,
        last_code_length=coder.last_code_length,
        output=output,
    )
