"""Huffman coding over Unicode code points, built from scratch.

Everything is written here rather than taken from the standard library:

* **Symbols** are Unicode code points (Python ``str`` characters, so Korean
  Hangul, emoji, U+E000 and an embedded NUL are each a distinct symbol).
* **Frequency table** — a sorted array of ``(code_point, frequency)`` entries
  kept in code-point order with binary-search lookup and insertion; no hash
  map. ``text`` / ``clearText`` replace the table with the counts derived
  from the text; ``freq`` edits a single entry in place (a count of ``0``
  removes the symbol). Any change to the table invalidates the built tree.
* **Tree builder** — a hand-written array-backed binary min-heap of
  ``(frequency, order_seq, node_id)`` entries, ordered by smallest frequency
  and then smallest ``order_seq``. Leaf nodes get sequences ``0..n-1`` in
  code-point order and each merged internal node gets the next strictly
  increasing sequence, so the tree is fully deterministic. Building with 0
  symbols is an error; building with 1 symbol yields a single leaf whose
  code is ``"0"``.
* **Codes** — left edges are ``0`` and right edges ``1``. The code table is
  produced by an iterative traversal with an explicit stack (no recursion,
  so a maximally skewed tree cannot overflow the call stack) and is listed
  in Unicode code-point order.
* **Encode / decode** — encode prints a bitstring; decode validates every
  bit strictly (only ``0`` and ``1``, complete code at the end).
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import HuffmanError

#: Largest frequency accepted by ``freq`` and by frequency summation.
MAX_FREQUENCY = 9223372036854775807


def format_code_point(code_point: int) -> str:
    """``U+0061`` style label: uppercase hex, at least four digits."""
    return f"U+{code_point:04X}"


def display_char(code_point: int) -> str:
    """The character itself, or ``\\uXXXX`` for C0 controls and DEL."""
    if code_point < 0x20 or code_point == 0x7F:
        return f"\\u{code_point:04X}"
    return chr(code_point)


class _Node:
    """One Huffman tree node (a leaf when *is_leaf* is true)."""

    __slots__ = (
        "freq",
        "seq",
        "node_id",
        "left",
        "right",
        "parent",
        "edge_bit",
        "is_leaf",
        "symbol",
    )

    def __init__(
        self,
        freq: int,
        seq: int,
        node_id: int,
        is_leaf: bool,
        symbol: int = -1,
    ) -> None:
        self.freq = freq
        self.seq = seq
        self.node_id = node_id
        self.left = -1
        self.right = -1
        self.parent = -1
        self.edge_bit = 0
        self.is_leaf = is_leaf
        self.symbol = symbol


def _heap_less(left: _Node, right: _Node) -> bool:
    """Orders heap entries by frequency first, then by sequence."""
    if left.freq != right.freq:
        return left.freq < right.freq
    return left.seq < right.seq


class _MinHeap:
    """Array-backed binary min-heap of tree nodes with counted comparisons.

    Sift-up counts one comparison per iteration (the entry against its
    parent). Sift-down counts one comparison between the right and left
    child when a right child exists, plus one comparison between the chosen
    child and the entry per iteration.
    """

    def __init__(self) -> None:
        self.items: List[_Node] = []
        self.pushes = 0
        self.pops = 0
        self.comparisons = 0

    def size(self) -> int:
        return len(self.items)

    def push(self, node: _Node) -> None:
        self.pushes += 1
        items = self.items
        items.append(node)
        index = len(items) - 1
        while index > 0:
            parent = (index - 1) // 2
            self.comparisons += 1
            if _heap_less(items[index], items[parent]):
                items[index], items[parent] = items[parent], items[index]
                index = parent
            else:
                break

    def pop(self) -> _Node:
        self.pops += 1
        items = self.items
        top = items[0]
        last = items.pop()
        size = len(items)
        if size == 0:
            return top
        items[0] = last
        index = 0
        while True:
            left = 2 * index + 1
            if left >= size:
                break
            best = left
            right = left + 1
            if right < size:
                self.comparisons += 1
                if _heap_less(items[right], items[left]):
                    best = right
            self.comparisons += 1
            if _heap_less(items[best], items[index]):
                items[index], items[best] = items[best], items[index]
                index = best
            else:
                break
        return top


def _lower_bound(entries: List[Tuple[int, int]], symbol: int) -> int:
    """First index whose code point is >= *symbol*."""
    low = 0
    high = len(entries)
    while low < high:
        middle = (low + high) // 2
        if entries[middle][0] < symbol:
            low = middle + 1
        else:
            high = middle
    return low


class Huffman:
    """State of one Huffman coding session: text, frequencies, tree, counters."""

    def __init__(self) -> None:
        self.text: List[int] = []
        self._freqs: List[Tuple[int, int]] = []
        self._nodes: List[_Node] = []
        self._root = -1
        self.built = False
        self._codes: List[Tuple[int, int, str]] = []

        # Cumulative counters (kept across clear).
        self.builds = 0
        self.heap_pushes = 0
        self.heap_pops = 0
        self.comparisons = 0
        self.merges = 0
        self.encodes = 0
        self.decodes = 0
        self.encoded_bits = 0
        self.decoded_chars = 0

        # Last encode result (reset by clear, not by text/freq/build).
        self._last_encoded: Optional[str] = None
        self.last_code_length: Optional[int] = None

    # -- text and frequency table ------------------------------------------

    @property
    def symbol_count(self) -> int:
        return len(self._freqs)

    @property
    def tree_nodes(self) -> int:
        return len(self._nodes) if self.built else 0

    def _invalidate_tree(self) -> None:
        self._nodes = []
        self._root = -1
        self.built = False
        self._codes = []

    def set_text(self, text: Optional[str]) -> None:
        """Replaces the text and rebuilds the frequency table from its counts."""
        code_points = [ord(char) for char in text] if text else []
        entries: List[Tuple[int, int]] = []
        for code_point in code_points:
            index = _lower_bound(entries, code_point)
            if index < len(entries) and entries[index][0] == code_point:
                entries[index] = (code_point, entries[index][1] + 1)
            else:
                entries.insert(index, (code_point, 1))
        self.text = code_points
        self._freqs = entries
        self._invalidate_tree()

    def clear_text(self) -> None:
        """Sets the text to empty (and therefore the frequency table too)."""
        self.text = []
        self._freqs = []
        self._invalidate_tree()

    def set_freq(self, symbol: int, count: int) -> None:
        """Sets one symbol's frequency; a count of 0 removes the symbol."""
        index = _lower_bound(self._freqs, symbol)
        found = index < len(self._freqs) and self._freqs[index][0] == symbol
        if count == 0:
            if found:
                del self._freqs[index]
        elif found:
            self._freqs[index] = (symbol, count)
        else:
            self._freqs.insert(index, (symbol, count))
        self._invalidate_tree()

    # -- building -----------------------------------------------------------

    def build(self) -> None:
        """Builds the deterministic Huffman tree and code table."""
        count = len(self._freqs)
        if count == 0:
            raise HuffmanError("cannot build a Huffman tree with no symbols.")

        nodes: List[_Node] = []
        for index, (symbol, freq) in enumerate(self._freqs):
            nodes.append(_Node(freq, index, index, True, symbol))

        heap = _MinHeap()
        for index in range(count):
            heap.push(nodes[index])

        merges = 0
        while heap.size() > 1:
            first = heap.pop()
            second = heap.pop()
            if first.freq > MAX_FREQUENCY - second.freq:
                raise HuffmanError("frequency overflow.")
            node_id = len(nodes)
            merged = _Node(first.freq + second.freq, node_id, node_id, False)
            merged.left = first.node_id
            merged.right = second.node_id
            nodes[first.node_id].parent = node_id
            nodes[first.node_id].edge_bit = 0
            nodes[second.node_id].parent = node_id
            nodes[second.node_id].edge_bit = 1
            nodes.append(merged)
            heap.push(merged)
            merges += 1

        root = heap.items[0].node_id

        # Commit the tree and the counters only after the whole build worked.
        self._nodes = nodes
        self._root = root
        self.built = True
        self.builds += 1
        self.heap_pushes += heap.pushes
        self.heap_pops += heap.pops
        self.comparisons += heap.comparisons
        self.merges += merges
        self._codes = self._generate_codes()

    def _generate_codes(self) -> List[Tuple[int, int, str]]:
        """Code table in code-point order from an iterative tree traversal."""
        count = len(self._freqs)
        if count == 1:
            return [(self._freqs[0][0], self._freqs[0][1], "0")]

        leaf_bits: List[Optional[str]] = [None] * count
        stack: List[int] = [self._root]
        while stack:
            node_id = stack.pop()
            node = self._nodes[node_id]
            if node.is_leaf:
                bits: List[str] = []
                current = node_id
                while self._nodes[current].parent != -1:
                    bits.append("1" if self._nodes[current].edge_bit else "0")
                    current = self._nodes[current].parent
                bits.reverse()
                leaf_bits[node_id] = "".join(bits)
            else:
                stack.append(node.right)
                stack.append(node.left)

        codes: List[Tuple[int, int, str]] = []
        for index in range(count):
            symbol, freq = self._freqs[index]
            codes.append((symbol, freq, leaf_bits[index] or ""))
        return codes

    # -- queries ------------------------------------------------------------

    def codes_lines(self) -> List[str]:
        """``codes``: one line per symbol in code-point order."""
        if not self.built:
            raise HuffmanError("no Huffman tree has been built.")
        lines: List[str] = []
        for symbol, freq, bits in self._codes:
            lines.append(
                f"{display_char(symbol)} ({format_code_point(symbol)}, "
                f"freq={freq}): {bits}"
            )
        return lines

    def tree_lines(self) -> List[str]:
        """``tree``: deterministic pre-order listing with 2-space indentation."""
        if not self.built:
            raise HuffmanError("no Huffman tree has been built.")
        lines: List[str] = []
        stack: List[Tuple[int, int]] = [(self._root, 0)]
        while stack:
            node_id, depth = stack.pop()
            node = self._nodes[node_id]
            indent = "  " * depth
            if node.is_leaf:
                lines.append(
                    f"{indent}freq={node.freq} {display_char(node.symbol)} "
                    f"({format_code_point(node.symbol)})"
                )
            else:
                lines.append(f"{indent}freq={node.freq} internal")
                stack.append((node.right, depth + 1))
                stack.append((node.left, depth + 1))
        return lines

    def dump_lines(self) -> List[str]:
        """``dump``: read-only view of the frequency table and build state."""
        lines: List[str] = [
            f"symbols: {len(self._freqs)}",
            f"built: {'yes' if self.built else 'no'}",
        ]
        for symbol, freq in self._freqs:
            lines.append(f"{display_char(symbol)} ({format_code_point(symbol)}): {freq}")
        return lines

    # -- encode / decode ----------------------------------------------------

    def encode(self, text: Optional[str]) -> str:
        """Encodes *text* (or the current text when ``None``) into a bitstring."""
        if not self.built:
            raise HuffmanError("no Huffman tree has been built.")
        code_points = (
            self.text if text is None else [ord(char) for char in text]
        )
        parts: List[str] = []
        for code_point in code_points:
            index = _lower_bound(self._freqs, code_point)
            if index >= len(self._freqs) or self._freqs[index][0] != code_point:
                raise HuffmanError(
                    f"symbol {display_char(code_point)} "
                    f"({format_code_point(code_point)}) "
                    "is not in the frequency table."
                )
            parts.append(self._codes[index][2])
        bits = "".join(parts)
        self.encodes += 1
        self.encoded_bits += len(bits)
        self._last_encoded = bits
        self.last_code_length = len(bits)
        return bits

    def decode(self, bits: Optional[str]) -> str:
        """Decodes a strict bitstring and returns the decoded characters."""
        if not self.built:
            raise HuffmanError("no Huffman tree has been built.")
        raw = "" if bits is None else bits
        decoded: List[int] = []

        if self._nodes[self._root].is_leaf:
            # Single-symbol tree: the only code is "0".
            symbol = self._nodes[self._root].symbol
            for char in raw:
                if char == "0":
                    decoded.append(symbol)
                elif char == "1":
                    raise HuffmanError(
                        "invalid bitstring: bit '1' does not match any code."
                    )
                else:
                    raise HuffmanError(
                        "invalid bitstring: unexpected character "
                        f"'{display_char(ord(char))}'."
                    )
        else:
            node_id = self._root
            for char in raw:
                if char == "0":
                    node_id = self._nodes[node_id].left
                elif char == "1":
                    node_id = self._nodes[node_id].right
                else:
                    raise HuffmanError(
                        "invalid bitstring: unexpected character "
                        f"'{display_char(ord(char))}'."
                    )
                node = self._nodes[node_id]
                if node.is_leaf:
                    decoded.append(node.symbol)
                    node_id = self._root
            if node_id != self._root:
                raise HuffmanError("invalid bitstring: incomplete code at end.")

        self.decodes += 1
        self.decoded_chars += len(decoded)
        return "".join(chr(code_point) for code_point in decoded)

    # -- reset --------------------------------------------------------------

    def clear(self) -> None:
        """Drops text, frequencies, tree and the last encode; keeps counters."""
        self.text = []
        self._freqs = []
        self._invalidate_tree()
        self._last_encoded = None
        self.last_code_length = None
