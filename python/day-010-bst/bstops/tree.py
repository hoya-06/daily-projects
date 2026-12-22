"""Binary search trees built from scratch: the plain BST and the AVL tree.

Both variants keep key/value pairs in the same node structure, use the same
Unicode code-point key order (:func:`compare_keys`), and share every
operation; they differ only in what happens on the way back up the path after
a structural change:

* :class:`PlainTree` — an unbalanced binary search tree. Heights are still
  maintained per node (so ``height`` and ``dump`` work), but no rotation is
  ever performed.
* :class:`AvlTree` — a self-balancing AVL tree. After every insert and delete
  each node on the path back to the root has its height refreshed and its
  balance factor ``height(left) - height(right)`` checked; a node whose
  balance factor leaves ``-1..1`` is repaired with one of four rotation cases:

  - ``LL`` — left-heavy, left child balanced or left-heavy: one right rotation;
  - ``RR`` — right-heavy, right child balanced or right-heavy: one left rotation;
  - ``LR`` — left-heavy, left child right-heavy: left rotate the child, then
    right rotate the node (two basic rotations);
  - ``RL`` — right-heavy, right child left-heavy: right rotate the child, then
    left rotate the node (two basic rotations).

  ``ll``, ``rr``, ``lr`` and ``rl`` count rebalance events of each case;
  ``rotations`` counts basic single rotations, so
  ``rotations = ll + rr + 2 * (lr + rl)``.

Every operation is iterative with an explicit stack, so a pathologically
skewed plain tree (for example keys inserted in sorted order) never exhausts
the language call stack.

Conventions shared by every operation:

* The height of an empty tree is 0; a leaf has height 1.
* The balance factor of a node is ``height(left) - height(right)`` (positive
  means left-heavy).
* ``comparisons`` counts key-to-key comparisons: one per node visited while
  searching, inserting, deleting, finding a predecessor/successor, or walking
  the pruned range query (two per node visited there: against the lower and
  the upper bound). Walking pointers only — ``min``, ``max``, the left spine
  walk to the in-order successor inside ``delete`` and every traversal — adds
  none.
* ``delete`` of a node with two children replaces its key and value with
  those of its in-order successor (the minimum of the right subtree) and
  removes the successor node, which has no left child. The delete is counted
  once, under the case of the node originally located: leaf (0 children),
  one child, or two children.
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .errors import TreeError

#: Traversal orders accepted by ``traversal ORDER``.
TRAVERSAL_ORDERS = ("inorder", "preorder", "postorder", "level")


def compare_keys(left: str, right: str) -> int:
    """Compares two keys in Unicode code-point order: -1, 0 or 1."""
    if left < right:
        return -1
    if left > right:
        return 1
    return 0


def _height(node: Optional["Node"]) -> int:
    return 0 if node is None else node.height


def _balance(node: Optional["Node"]) -> int:
    if node is None:
        return 0
    return _height(node.left) - _height(node.right)


def _rotate_right(node: "Node") -> "Node":
    """Single right rotation (LL case): the left child becomes the root."""
    pivot = node.left
    assert pivot is not None
    node.left = pivot.right
    pivot.right = node
    node.height = 1 + max(_height(node.left), _height(node.right))
    pivot.height = 1 + max(_height(pivot.left), _height(pivot.right))
    return pivot


def _rotate_left(node: "Node") -> "Node":
    """Single left rotation (RR case): the right child becomes the root."""
    pivot = node.right
    assert pivot is not None
    node.right = pivot.left
    pivot.left = node
    node.height = 1 + max(_height(node.left), _height(node.right))
    pivot.height = 1 + max(_height(pivot.left), _height(pivot.right))
    return pivot


class Node:
    """One node of the tree: a key/value pair, two children and its height."""

    __slots__ = ("key", "value", "left", "right", "height")

    def __init__(self, key: str, value: str) -> None:
        self.key = key
        self.value = value
        self.left: Optional[Node] = None
        self.right: Optional[Node] = None
        self.height = 1


class BinarySearchTree:
    """A binary search tree; the base class holds the shared behaviour."""

    variant_name = "plain"
    is_balanced = False

    def __init__(self) -> None:
        self.root: Optional[Node] = None
        self.size = 0
        self.comparisons = 0
        self.rotations = 0
        self.ll = 0
        self.rr = 0
        self.lr = 0
        self.rl = 0
        self.deletes = 0
        self.deletes_leaf = 0
        self.deletes_one_child = 0
        self.deletes_two_children = 0

    # -- path maintenance ---------------------------------------------------

    def _fix(self, node: Node) -> Node:
        """Hook called on the way up from a change; plain trees do nothing."""
        return node

    def _walk_up(
        self, chain: List[Tuple[Node, int]], subtree: Optional[Node]
    ) -> Optional[Node]:
        """Reattaches ``subtree`` along ``chain`` (top to bottom) and fixes heights.

        Each entry is ``(node, direction)`` where direction 0 means the change
        is in ``node.left`` and 1 means ``node.right``. Returns the new root of
        the whole changed subtree.
        """
        for node, direction in reversed(chain):
            if direction == 0:
                node.left = subtree
            else:
                node.right = subtree
            node.height = 1 + max(_height(node.left), _height(node.right))
            subtree = self._fix(node)
        return subtree

    # -- lookups ------------------------------------------------------------

    def _find(self, key: str) -> Optional[Node]:
        node = self.root
        while node is not None:
            self.comparisons += 1
            result = compare_keys(key, node.key)
            if result == 0:
                return node
            if result < 0:
                node = node.left
            else:
                node = node.right
        return None

    def search(self, key: str) -> str:
        """Returns the value stored under *key*, or raises :class:`TreeError`."""
        node = self._find(key)
        if node is None:
            raise TreeError(f"key '{key}' not found.")
        return node.value

    def contains(self, key: str) -> bool:
        """Whether *key* is in the tree (counts the comparisons it took)."""
        return self._find(key) is not None

    # -- insert -------------------------------------------------------------

    def insert(self, key: str, value: str) -> bool:
        """Inserts or updates *key*; returns ``True`` when a value was overwritten."""
        chain: List[Tuple[Node, int]] = []
        node = self.root
        while node is not None:
            self.comparisons += 1
            result = compare_keys(key, node.key)
            if result == 0:
                node.value = value
                return True
            if result < 0:
                chain.append((node, 0))
                node = node.left
            else:
                chain.append((node, 1))
                node = node.right
        self.root = self._walk_up(chain, Node(key, value))
        self.size += 1
        return False

    # -- delete -------------------------------------------------------------

    def delete(self, key: str) -> None:
        """Removes *key*; raises :class:`TreeError` when it is not present."""
        chain: List[Tuple[Node, int]] = []
        node = self.root
        while node is not None:
            self.comparisons += 1
            result = compare_keys(key, node.key)
            if result == 0:
                break
            if result < 0:
                chain.append((node, 0))
                node = node.left
            else:
                chain.append((node, 1))
                node = node.right
        if node is None:
            raise TreeError(f"key '{key}' not found.")

        target = node
        if target.left is None and target.right is None:
            case = 0
            self.root = self._walk_up(chain, None)
        elif target.left is None or target.right is None:
            case = 1
            only_child = target.right if target.left is None else target.left
            self.root = self._walk_up(chain, only_child)
        else:
            case = 2
            # In-order successor: the leftmost node of the right subtree.
            # Record the path from target.right down to the successor so the
            # height and balance repairs can walk back up it.
            successor_chain: List[Tuple[Node, int]] = []
            successor = target.right
            while successor.left is not None:
                successor_chain.append((successor, 0))
                successor = successor.left
            target.key = successor.key
            target.value = successor.value
            after = successor.right
            new_right = self._walk_up(successor_chain, after)
            self.root = self._walk_up(chain + [(target, 1)], new_right)

        self.size -= 1
        self.deletes += 1
        if case == 0:
            self.deletes_leaf += 1
        elif case == 1:
            self.deletes_one_child += 1
        else:
            self.deletes_two_children += 1

    # -- extremes, neighbours ----------------------------------------------

    def min_key(self) -> str:
        """The smallest key; raises :class:`TreeError` on an empty tree."""
        if self.root is None:
            raise TreeError("tree is empty.")
        node = self.root
        while node.left is not None:
            node = node.left
        return node.key

    def max_key(self) -> str:
        """The largest key; raises :class:`TreeError` on an empty tree."""
        if self.root is None:
            raise TreeError("tree is empty.")
        node = self.root
        while node.right is not None:
            node = node.right
        return node.key

    def predecessor(self, key: str) -> str:
        """The largest key strictly less than *key*."""
        node = self.root
        candidate: Optional[Node] = None
        while node is not None:
            self.comparisons += 1
            if compare_keys(key, node.key) <= 0:
                node = node.left
            else:
                candidate = node
                node = node.right
        if candidate is None:
            raise TreeError(f"key '{key}' has no predecessor.")
        return candidate.key

    def successor(self, key: str) -> str:
        """The smallest key strictly greater than *key*."""
        node = self.root
        candidate: Optional[Node] = None
        while node is not None:
            self.comparisons += 1
            if compare_keys(key, node.key) >= 0:
                node = node.right
            else:
                candidate = node
                node = node.left
        if candidate is None:
            raise TreeError(f"key '{key}' has no successor.")
        return candidate.key

    # -- shape and contents -------------------------------------------------

    @property
    def height(self) -> int:
        """Height of the tree: 0 when empty, 1 for a single leaf."""
        return _height(self.root)

    def leaves(self) -> int:
        """Number of nodes without children (0 when empty)."""
        if self.root is None:
            return 0
        count = 0
        stack = [self.root]
        while stack:
            node = stack.pop()
            if node.left is None and node.right is None:
                count += 1
            else:
                if node.left is not None:
                    stack.append(node.left)
                if node.right is not None:
                    stack.append(node.right)
        return count

    def clear(self) -> None:
        """Removes every node; the statistics counters are kept."""
        self.root = None
        self.size = 0

    def keys(self) -> List[str]:
        """All keys in ascending order (in-order traversal)."""
        return self.traverse("inorder")

    def traverse(self, order: str) -> List[str]:
        """Returns the keys in the requested traversal order."""
        result: List[str] = []
        if self.root is None:
            return result
        if order == "inorder":
            stack: List[Node] = []
            node: Optional[Node] = self.root
            while stack or node is not None:
                while node is not None:
                    stack.append(node)
                    node = node.left
                node = stack.pop()
                result.append(node.key)
                node = node.right
        elif order == "preorder":
            stack = [self.root]
            while stack:
                node = stack.pop()
                result.append(node.key)
                if node.right is not None:
                    stack.append(node.right)
                if node.left is not None:
                    stack.append(node.left)
        elif order == "postorder":
            stack = [(self.root, False)]
            while stack:
                node, visited = stack.pop()
                if visited:
                    result.append(node.key)
                else:
                    stack.append((node, True))
                    if node.right is not None:
                        stack.append((node.right, False))
                    if node.left is not None:
                        stack.append((node.left, False))
        elif order == "level":
            queue: List[Node] = [self.root]
            head = 0
            while head < len(queue):
                node = queue[head]
                head += 1
                result.append(node.key)
                if node.left is not None:
                    queue.append(node.left)
                if node.right is not None:
                    queue.append(node.right)
        else:  # pragma: no cover - the parser rejects other orders
            raise ValueError(f"unknown traversal order '{order}'")
        return result

    def between(self, low: str, high: str) -> List[str]:
        """Keys ``low <= key <= high`` in ascending order.

        A pruned in-order walk: a node's left subtree is visited only when
        ``low <= node.key``, its right subtree only when ``node.key <= high``.
        Each visited node costs two comparisons (against ``low`` and
        ``high``), recorded the first time it is examined.
        """
        result: List[str] = []
        if self.root is None:
            return result
        # frame: [node, stage, cmp_low, cmp_high]
        stack = [[self.root, 0, 0, 0]]
        while stack:
            frame = stack[-1]
            node = frame[0]
            if frame[1] == 0:
                self.comparisons += 1
                cmp_low = compare_keys(low, node.key)
                frame[2] = cmp_low
                frame[1] = 1
                if cmp_low <= 0 and node.left is not None:
                    stack.append([node.left, 0, 0, 0])
            elif frame[1] == 1:
                self.comparisons += 1
                cmp_high = compare_keys(node.key, high)
                frame[3] = cmp_high
                if frame[2] <= 0 and cmp_high <= 0:
                    result.append(node.key)
                frame[1] = 2
                if cmp_high <= 0 and node.right is not None:
                    stack.append([node.right, 0, 0, 0])
            else:
                stack.pop()
        return result

    def dump_lines(self) -> List[str]:
        """One line per node in pre-order: ``<indent>key=value (h=H, bf=B)``.

        The indent is two spaces per depth, so the shape of the tree is
        visible; ``h`` is the node's height and ``bf`` its balance factor.
        """
        lines: List[str] = []
        if self.root is None:
            return lines
        stack: List[Tuple[Node, int]] = [(self.root, 0)]
        while stack:
            node, depth = stack.pop()
            lines.append(
                "  " * depth
                + f"{node.key}={node.value} (h={node.height}, bf={_balance(node)})"
            )
            if node.right is not None:
                stack.append((node.right, depth + 1))
            if node.left is not None:
                stack.append((node.left, depth + 1))
        return lines


class PlainTree(BinarySearchTree):
    """An unbalanced binary search tree: heights maintained, no rotations."""

    variant_name = "plain"
    is_balanced = False


class AvlTree(BinarySearchTree):
    """A self-balancing AVL tree, repairing the path after insert and delete."""

    variant_name = "avl"
    is_balanced = True

    def _fix(self, node: Node) -> Node:
        balance = _balance(node)
        if balance > 1:
            left = node.left
            assert left is not None
            if _balance(left) >= 0:
                self.ll += 1
                self.rotations += 1
                return _rotate_right(node)
            self.lr += 1
            self.rotations += 2
            node.left = _rotate_left(left)
            return _rotate_right(node)
        if balance < -1:
            right = node.right
            assert right is not None
            if _balance(right) <= 0:
                self.rr += 1
                self.rotations += 1
                return _rotate_left(node)
            self.rl += 1
            self.rotations += 2
            node.right = _rotate_right(right)
            return _rotate_left(node)
        return node


def make_tree(variant: str) -> BinarySearchTree:
    """Creates the tree for ``plain`` or ``avl``."""
    if variant == "plain":
        return PlainTree()
    if variant == "avl":
        return AvlTree()
    raise ValueError(f"unknown variant '{variant}'")
