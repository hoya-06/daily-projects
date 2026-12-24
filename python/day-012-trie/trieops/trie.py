"""A character trie (prefix tree) built from scratch over Unicode code points.

Every node holds its children as a list of ``(code_point, child)`` pairs kept
sorted ascending by code point. There is no hash map anywhere: finding a
child scans that small sorted list, inserting a new edge splices it in place,
and every traversal (``keys``, ``dump``, ``words``) walks the children in
code-point order — so Python, Java and C see the same tree shape, the same
ordering and the same counters.

The root always exists and counts as one node: an empty trie has
``nodes == 1`` and ``height == 0``. Words are never empty (a word is a single
non-blank script token), so the root is never the end of a word.

Counter rules (identical in all three languages):

* ``inserts`` — every word insertion attempt, from ``insert`` and from each
  word of ``build``; ``duplicates`` — attempts where the word was already
  stored.
* ``deletes`` — successful ``delete`` commands; ``prunedNodes`` — nodes
  removed by bottom-up pruning after a delete (never counted for ``clear`` or
  the clear inside ``build``).
* ``lookups`` — one per ``contains``, ``startsWith``, ``count``, ``keys`` or
  ``longestPrefix`` command.
* ``charsVisited`` — one per code point examined while walking down from the
  root for ``insert``, ``contains``, ``startsWith``, ``count``, ``delete``,
  ``keys``, ``longestPrefix`` and each word of ``build``. A walk that fails
  at a character counts that character too. Walking subtrees to enumerate
  ``keys``, ``dump``, ``height`` or the stats ``words`` costs nothing.
* ``builds`` — one per ``build`` command; ``build`` clears the trie and then
  inserts its words in order, so its attempts, duplicates and character steps
  count exactly like ``insert`` commands.
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import TrieError


class Node:
    """One trie node: sorted child edges, a word-end flag and a subtree count."""

    __slots__ = ("edges", "terminal", "word_count")

    def __init__(self) -> None:
        #: ``(code_point, child)`` pairs sorted ascending by code point.
        self.edges: List[Tuple[int, "Node"]] = []
        self.terminal = False
        self.word_count = 0


class Trie:
    """Character trie over Unicode code points with deterministic counters."""

    def __init__(self) -> None:
        self.root = Node()
        self.size = 0
        self.nodes = 1  # live nodes, including the root
        self.inserts = 0
        self.duplicates = 0
        self.deletes = 0
        self.pruned_nodes = 0
        self.lookups = 0
        self.builds = 0
        self.chars_visited = 0

    # -- child lookup ---------------------------------------------------------

    @staticmethod
    def _find_child(node: Node, code_point: int) -> Tuple[int, Optional[Node]]:
        """Returns ``(edge index, child)``; child is ``None`` when absent.

        The index is the position where a new edge with *code_point* belongs,
        keeping the edge list sorted.
        """
        edges = node.edges
        index = 0
        count = len(edges)
        while index < count and edges[index][0] < code_point:
            index += 1
        if index < count and edges[index][0] == code_point:
            return index, edges[index][1]
        return index, None

    def _walk(self, text: str) -> Optional[Node]:
        """Follows *text* from the root, counting one character step each."""
        node = self.root
        for char in text:
            self.chars_visited += 1
            _, child = self._find_child(node, ord(char))
            if child is None:
                return None
            node = child
        return node

    # -- mutation -------------------------------------------------------------

    def insert(self, word: str) -> None:
        """Inserts *word*; a word already stored counts as a duplicate."""
        self.inserts += 1
        node = self.root
        for char in word:
            code_point = ord(char)
            self.chars_visited += 1
            index, child = self._find_child(node, code_point)
            if child is None:
                child = Node()
                node.edges.insert(index, (code_point, child))
                self.nodes += 1
            node = child

        if node.terminal:
            self.duplicates += 1
            return

        node.terminal = True
        self.size += 1
        # Refresh subtree word counts along the path (root first).
        walk = self.root
        walk.word_count += 1
        for char in word:
            _, walk = self._find_child(walk, ord(char))
            walk.word_count += 1

    def delete(self, word: str) -> None:
        """Removes *word* and prunes the nodes that no longer lead to a word."""
        node = self.root
        for char in word:
            self.chars_visited += 1
            _, child = self._find_child(node, ord(char))
            if child is None:
                raise TrieError(f"word '{word}' not found.")
            node = child
        if not node.terminal:
            raise TrieError(f"word '{word}' not found.")

        node.terminal = False
        self.size -= 1
        self.deletes += 1

        # Decrement subtree word counts along the path.
        walk = self.root
        walk.word_count -= 1
        for char in word:
            _, walk = self._find_child(walk, ord(char))
            walk.word_count -= 1

        # Prune the first dead node on the path (its whole subtree is dead).
        parent = self.root
        for char in word:
            code_point = ord(char)
            index, child = self._find_child(parent, code_point)
            if child is None:  # pragma: no cover - the path was just walked
                return
            if child.word_count == 0:
                del parent.edges[index]
                pruned = _count_subtree(child)
                self.pruned_nodes += pruned
                self.nodes -= pruned
                return
            parent = child

    def clear(self) -> None:
        """Removes every word; counters are kept and the root remains."""
        self.root = Node()
        self.size = 0
        self.nodes = 1

    def build(self, words: List[str]) -> None:
        """Replaces the contents with *words*, inserted in order."""
        self.clear()
        self.builds += 1
        for word in words:
            self.insert(word)

    # -- queries --------------------------------------------------------------

    def contains(self, word: str) -> bool:
        """Whether *word* itself is stored."""
        self.lookups += 1
        node = self._walk(word)
        return node is not None and node.terminal

    def starts_with(self, prefix: str) -> bool:
        """Whether at least one stored word begins with *prefix*."""
        self.lookups += 1
        node = self._walk(prefix)
        return node is not None and node.word_count > 0

    def count(self, prefix: str) -> int:
        """Number of stored words that begin with *prefix*."""
        self.lookups += 1
        node = self._walk(prefix)
        return 0 if node is None else node.word_count

    def keys(self, prefix: str) -> List[str]:
        """All stored words beginning with *prefix*, in code-point order."""
        self.lookups += 1
        node = self._walk(prefix)
        if node is None:
            return []
        return self._collect(node, prefix)

    def longest_prefix(self, text: str) -> str:
        """Longest stored word that is a prefix of *text*."""
        self.lookups += 1
        node = self.root
        best = -1
        depth = 0
        for char in text:
            self.chars_visited += 1
            _, child = self._find_child(node, ord(char))
            if child is None:
                break
            node = child
            depth += 1
            if node.terminal:
                best = depth
        if best < 0:
            raise TrieError(f"no stored word is a prefix of '{text}'.")
        return text[:best]

    # -- whole-trie views -----------------------------------------------------

    def all_words(self) -> List[str]:
        """Every stored word in code-point order (no counters change)."""
        return self._collect(self.root, "")

    def height(self) -> int:
        """Maximum depth in edges: the longest stored word's code-point length."""
        best = 0
        stack: List[Tuple[Node, int]] = [(self.root, 0)]
        while stack:
            node, depth = stack.pop()
            if depth > best:
                best = depth
            for _, child in node.edges:
                stack.append((child, depth + 1))
        return best

    def dump_lines(self) -> List[str]:
        """Pre-order dump of the nodes below the root, children in code-point order."""
        lines: List[str] = []
        stack: List[Tuple[int, int, Node]] = []
        for code_point, child in reversed(self.root.edges):
            stack.append((code_point, 0, child))
        while stack:
            code_point, depth, node = stack.pop()
            marker = ", terminal" if node.terminal else ""
            lines.append(
                f"{'  ' * depth}{format_code_point(code_point)} "
                f"{display_char(code_point)} (words={node.word_count}{marker})"
            )
            for edge_cp, child in reversed(node.edges):
                stack.append((edge_cp, depth + 1, child))
        return lines

    def _collect(self, node: Node, prefix: str) -> List[str]:
        """Pre-order words under *node*, each prefixed with *prefix*."""
        words: List[str] = []
        if node.terminal:
            words.append(prefix)
        path: List[str] = list(prefix)
        stack_nodes: List[Node] = [node]
        stack_next: List[int] = [0]
        while stack_nodes:
            current = stack_nodes[-1]
            index = stack_next[-1]
            if index < len(current.edges):
                stack_next[-1] = index + 1
                code_point, child = current.edges[index]
                path.append(chr(code_point))
                if child.terminal:
                    words.append("".join(path))
                stack_nodes.append(child)
                stack_next.append(0)
            else:
                stack_nodes.pop()
                stack_next.pop()
                if stack_nodes:
                    path.pop()
        return words


def _count_subtree(node: Node) -> int:
    """Counts the nodes in the subtree rooted at *node* (including itself)."""
    count = 0
    stack: List[Node] = [node]
    while stack:
        current = stack.pop()
        count += 1
        for _, child in current.edges:
            stack.append(child)
    return count


def format_code_point(code_point: int) -> str:
    """``U+0061`` style label: uppercase hex, at least four digits."""
    return f"U+{code_point:04X}"


def display_char(code_point: int) -> str:
    """The character itself, or ``\\uXXXX`` for C0 controls and DEL."""
    if code_point < 0x20 or code_point == 0x7F:
        return f"\\u{code_point:04X}"
    return chr(code_point)
