# Day 010 — binary search tree from scratch: plain BST and AVL tree (C11)

A command-line runner for a binary search tree implemented **from scratch twice**: once as an
unbalanced **plain BST** and once as a self-balancing **AVL tree** with per-node height and
balance factor, LL / RR / LR / RL rotation counting and a basic single-rotation total. A small
operation script drives the tree — `insert`, `search`, `contains`, `delete`, `min`, `max`,
`predecessor`, `successor`, `height`, `size`, `empty`, `clear`, `traversal`,
`between`, `dump` — and both variants are held to the same observable behaviour, byte for
byte.

This is the third day of Week 2 (core data structures from scratch). Neither variant uses a
library tree: every node is a `malloc`-allocated `bo_node` with its own left and right
pointers and its stored height, and the whole tree is freed without recursion when a run
ends. Keys are ordered by **Unicode code point** — UTF-8 byte order (`memcmp` on slices)
preserves code-point order exactly, so comparison is a slice compare that honours length and
embedded NUL bytes. Every operation is iterative with an explicit stack, so a pathologically
skewed plain tree never exhausts the call stack. Inputs are strict UTF-8 (one leading BOM
ignored, invalid bytes reported with their byte offset), LF, CRLF and bare CR all end a line,
and the three implementations print byte-identical output; that equality is checked with
`cmp` over 386 cases covering output, stats and JSON for both variants, rotations, delete
cases, traversals, Korean and emoji keys, BOM and line endings, every syntax and runtime
error with its position, invalid UTF-8, standard input and the CLI.

This is the C implementation of Day 010. It is C11 with no external dependencies and builds
warning-free with `-std=c11 -Wall -Wextra -Wpedantic`.

## Features

- **Two variants behind `--variant plain|avl`** (default `plain`):
  - `plain` — an unbalanced binary search tree. Heights are still maintained per node (so
    `height` and `dump` work), but no rotation is ever made.
  - `avl` — a self-balancing AVL tree. After every insert and delete, each node on the path
    back to the root has its height refreshed and its balance factor
    `height(left) - height(right)` checked; a node leaving `-1..1` is repaired by one of
    four rotation cases:
    - `LL` — left-heavy, left child balanced or left-heavy: one right rotation;
    - `RR` — right-heavy, right child balanced or right-heavy: one left rotation;
    - `LR` — left-heavy, left child right-heavy: left rotate the child, then right rotate;
    - `RL` — right-heavy, right child left-heavy: right rotate the child, then left rotate.
- **Rotation accounting**: `ll`, `rr`, `lr` and `rl` count rebalance events of each case;
  `rotations` counts basic single rotations, so `rotations = ll + rr + 2 * (lr + rl)`.
  For the plain variant all five print `-` in `--stats` and `null` in `--json`.
- **Key/value nodes**: `insert K V` inserts a new key or replaces an existing key's value
  (counted in `overwrites`); `search K` prints the value (missing key is a runtime error),
  `contains K` prints `true`/`false`.
- **Standard two-child delete**: a node with two children is replaced by its in-order
  successor (the minimum of its right subtree), whose node (no left child) is then unlinked
  and freed. Each successful delete is counted once under the case of the node originally
  located: `deletesLeaf` (0 children), `deletesOneChild` (1) or `deletesTwoChildren` (2).
- **Queries**: `min`, `max`, `predecessor K`, `successor K` (strictly smaller / strictly
  larger; they work even when `K` itself is absent), `height`, `size`, `empty`, `clear`,
  `traversal inorder|preorder|postorder|level`, `between LO HI` (inclusive, ascending,
  pruned in-order walk), and `dump` (one line per node in pre-order with two-space indent,
  `key=value (h=H, bf=B)`).
- **Operation-script CLI**: one command per line; spaces and tabs separate tokens; blank
  lines are skipped; a line whose first non-blank character is `#` is a comment, so a `#`
  inside a key or value is kept. The whole script is parsed before anything runs, so a
  syntax error anywhere wins over an earlier runtime failure, and a failed run prints no
  partial output.
- **Strict input handling**: invalid UTF-8 is reported with the byte offset of the first
  bad sequence; one leading U+FEFF is dropped; LF, CRLF and bare CR all end a line. Errors
  carry `line N, column M` in code points.
- **Rich deterministic statistics**: `--stats` key/value rows padded to 20 columns and
  `--json` with the same numbers — variant, nodes, peak nodes, height, leaves, operations,
  inserts, overwrites, deletes and the three delete cases, lookups, comparisons, rotations
  (total, LL, RR, LR, RL) and the current keys sorted by code point.
- **A clean CLI**: `-v`/`--variant NAME` (also `--variant=NAME`), `--stats`, `--json`,
  `-h`/`--help`, and exit statuses `0` success, `2` usage or script error, `3` unreadable
  script or invalid UTF-8.
- **979 dependency-free checks** in `test_bstops`, clean under
  `-fsanitize=undefined -fno-sanitize-recover=all`.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. `KEY`, `VALUE`, `LO` and `HI` are single non-blank tokens; they may be any other text (Korean, emoji, `#`, `=`, even NUL). |
| **Commands** | `insert K V`, `search K`, `contains K`, `delete K`, `predecessor K`, `successor K`, `min`, `max`, `height`, `size`, `empty`, `clear`, `traversal inorder\|preorder\|postorder\|level`, `between LO HI`, `dump`. |
| **Key order** | Unicode code point order: UTF-8 byte order (`memcmp` on slices, then length) preserves code-point order. |
| **Height and balance** | The height of an empty tree is 0; a leaf has height 1. The balance factor of a node is `height(left) - height(right)` (positive = left-heavy). |
| **Insert** | Search from the root; each visited node is one comparison. An existing key has its value replaced (`overwrites`) and no structural change happens. A new key becomes a leaf and the path back to the root refreshes heights (and repairs balance in AVL). |
| **AVL repair** | After refreshing a node's height on the way up: `bf > 1` with left child `bf >= 0` is `LL` (one right rotation); `bf > 1` otherwise `LR` (left rotation on the child, right on the node); `bf < -1` with right child `bf <= 0` is `RR` (one left rotation); `bf < -1` otherwise `RL` (right rotation on the child, left on the node). `rotations = ll + rr + 2 * (lr + rl)`. |
| **Delete** | Search from the root; each visited node is one comparison; a missing key is a runtime error. A leaf is removed; a one-child node is replaced by its only child; a two-child node takes its in-order successor's key and value (minimum of the right subtree) and the successor node (no left child, possibly a right child) is unlinked. The case counted is the located node's original case. The path back to the root refreshes heights (and repairs balance in AVL). |
| **Comparisons** | Key-to-key comparisons: one per node visited by `insert`, `search`, `contains`, `delete`, `predecessor` or `successor`; two per node visited by `between` (against `LO` and `HI`). Pointer-only walks — `min`, `max`, the successor walk inside `delete`, and all traversals — add none. |
| **Operation output** | `insert`, `delete`, `clear` print nothing. `search K` prints the value (missing: `key 'K' not found.`); `contains K` prints `true`/`false`; `min`/`max` print the extreme key (empty: `tree is empty.`); `predecessor K`/`successor K` print the neighbour (none: `key 'K' has no predecessor.` / `key 'K' has no successor.`); `height`/`size` print a decimal; `empty` prints `true`/`false`; `traversal ORDER` prints `[k1, k2]` (`[]` when empty); `between LO HI` prints the inclusive range as `[k1, k2]` (`[]` when none or when `LO > HI`); `dump` prints one line per node in pre-order, two spaces of indent per depth: `key=value (h=H, bf=B)`. |
| **Stats output** | Rows `variant`, `nodes`, `peakNodes`, `height`, `leaves`, `operations`, `inserts`, `overwrites`, `deletes`, `deletesLeaf`, `deletesOneChild`, `deletesTwoChildren`, `lookups`, `comparisons`, `rotations`, `ll`, `rr`, `lr`, `rl`, `keys`, keys padded to 20 columns then two spaces. `operations` counts executed commands; `inserts` counts insert commands (overwrites included); `overwrites` counts inserts that replaced an existing value; `lookups` counts `search` and `contains` commands; `peakNodes` is the largest node count reached; `keys` is `[k1, k2]` in ascending order. For `plain`, `rotations`, `ll`, `rr`, `lr`, `rl` print `-`. |
| **JSON output** | A pretty-printed object with the same fields. `rotations`, `ll`, `rr`, `lr`, `rl` are `null` for `plain`; `keys` is a one-line array of quoted strings, `[]` when empty. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, missing key, empty tree, no predecessor/successor); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'bstops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `option '-v' requires a value.` / `option '--variant' requires a value.` | Missing option value |
| `invalid variant 'x': expected 'plain' or 'avl'.` | Unknown variant name |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `insert requires two arguments.` / `between requires two arguments.` | Two-argument command with fewer than two tokens (column after the command) |
| `<command> requires an argument.` | One-argument command with no argument (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `invalid traversal order 'x': expected inorder, preorder, postorder or level.` | `traversal` with an unknown order (column of the order token) |
| `key 'K' not found.` | `search` or `delete` for a key not in the tree (position of the command) |
| `tree is empty.` | `min` or `max` on an empty tree |
| `key 'K' has no predecessor.` / `key 'K' has no successor.` | No key strictly below / above `K` |
| `cannot read 'path': No such file or directory` | Unreadable or missing file |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-010-bst/
├── bstops.h          public types, tree API, engine and renderer declarations
├── bstops.c          buffer, strict UTF-8, source reading, parsing, tree, engine, reports
├── main.c            hand-written argument parser, usage, exit statuses
├── test_bstops.c     dependency-free test harness (979 checks)
├── samples/
│   └── sample.bst    inserts, rotations, traversals, delete cases, Korean and emoji keys
├── Makefile          build, test, run, clean
└── README.md
```

`bstops.c` is split into eight numbered sections: buffer and key lists, UTF-8 validation,
source reading and line splitting, script parsing, key order, the tree, the engine, and the
stats/JSON renderers.

## Design notes

**One tree struct, variant-aware repair.** `bo_tree` carries the root, size, counters and a
`bo_variant` flag. Insert and delete both record a path of `(node, direction)` steps on an
explicit `bo_path` and call `walk_up`, which reattaches the changed subtree, refreshes heights
and calls `fix_node`; for a plain tree `fix_node` returns the node unchanged, for an AVL tree
it checks the balance factor and performs the LL/RR/LR/RL rotation. `rotations` counts basic
single rotations (`ll + rr + 2 * (lr + rl)`, one for LL/RR, two for LR/RL).

**No recursion anywhere in the tree.** Insert, delete, traversals, `between`, `dump`, leaf
counting and freeing the tree are all iterative with dynamically grown stacks or queues.
`free_nodes` frees a whole subtree in O(n) time with no extra memory by rotating each left
child up (the classic pointer-walk free). A skewed 1500-node plain tree is built, traversed,
dumped and cleared in the test harness without approaching the call stack limit.

**Two-child delete without double counting.** After locating the target, a two-child delete
copies the in-order successor's key and value into the target, records the path from
`target.right` down to the successor (always left steps), calls `walk_up` on that path with
`successor->right` as the replacement, frees the successor node, then appends `(target, 1)`
to the original path and calls `walk_up` again so `target` itself and its ancestors are
height-fixed and rebalanced. `deletes` and its three case counters are updated once, under
the located node's original case.

**Slices keep key memory zero-copy.** Every token is a `bo_slice` pointing into the decoded
source text (which stays alive until after rendering), so nodes allocate only their own
struct, and comparison is a length-aware `memcmp` that handles embedded NUL bytes and
preserves UTF-8 code-point order. Error messages containing keys copy the raw key bytes
explicitly so a NUL inside a key is not lost to `%.*s`.

**The tree is the only thing built from scratch.** No library containers stand in for the
tree; the only dynamic arrays are simple growable stacks/queues/paths for the iterative
algorithms. The test harness's random AVL check keeps its reference in a sorted C array.

**The CLI is part of one specification.** `main.c` parses arguments by hand like the Python
and Java versions, so all three accept the same options and print the same usage and error
messages byte for byte. Exit statuses are 0 success, 2 usage or script error, 3 unreadable or
invalid input.

## Building and running

```bash
cd c/day-010-bst
make                                   # cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o bstops main.c bstops.c
make run                               # ./bstops samples/sample.bst
./bstops --variant avl samples/sample.bst
./bstops --variant avl --stats samples/sample.bst
./bstops --variant avl --json samples/sample.bst
printf 'insert b 2\ninsert a 1\ntraversal inorder\n' | ./bstops
./bstops --help
make test                              # builds and runs ./test_bstops
make clean                             # removes bstops and test_bstops
```

For the sanitizer check:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -fsanitize=undefined -fno-sanitize-recover=all \
   -o test_bstops test_bstops.c bstops.c && ./test_bstops
```

The build compiles with zero warnings under `-std=c11 -Wall -Wextra -Wpedantic`, and the test
suite runs clean under UBSan.

## Example output

```
$ ./bstops samples/sample.bst
6
3
false
true
false
d
10
50
30
50
20
30
[10, 20, 25, 30, 40, 50]
[30, 20, 10, 25, 40, 50]
[10, 25, 20, 50, 40, 30]
[30, 20, 40, 10, 25, 50]
[20, 25, 30, 40]
30=c (h=3, bf=0)
  20=b (h=2, bf=0)
    10=a (h=1, bf=0)
    25=f (h=1, bf=0)
  40=d (h=2, bf=-1)
    50=e (h=1, bf=0)
FORTY
3
3
[10, 20, 50]
50=e (h=3, bf=2)
  20=b (h=2, bf=1)
    10=a (h=1, bf=0)
10
👋
[10, 20, 50, 안녕, 👋]
[안녕, 👋]
false
[10, 20, 50, 👋]
true
0
0

$ ./bstops --variant avl --stats samples/sample.bst
variant               avl
nodes                 0
peakNodes             6
height                0
leaves                0
operations            47
inserts               9
overwrites            1
deletes               4
deletesLeaf           1
deletesOneChild       1
deletesTwoChildren    2
lookups               5
comparisons           70
rotations             6
ll                    2
rr                    2
lr                    0
rl                    1
keys                  []

$ ./bstops --stats samples/sample.bst
variant               plain
nodes                 0
peakNodes             6
height                0
leaves                0
operations            47
inserts               9
overwrites            1
deletes               4
deletesLeaf           1
deletesOneChild       2
deletesTwoChildren    1
lookups               5
comparisons           62
rotations             -
ll                    -
rr                    -
lr                    -
rl                    -
keys                  []

$ ./bstops --variant avl --json samples/sample.bst
{
  "variant": "avl",
  "nodes": 0,
  "peakNodes": 6,
  "height": 0,
  "leaves": 0,
  "operations": 47,
  "inserts": 9,
  "overwrites": 1,
  "deletes": 4,
  "deletesLeaf": 1,
  "deletesOneChild": 1,
  "deletesTwoChildren": 2,
  "lookups": 5,
  "comparisons": 70,
  "rotations": 6,
  "ll": 2,
  "rr": 2,
  "lr": 0,
  "rl": 1,
  "keys": []
}

$ printf 'insert b 2\ninsert a 1\nsearch missing\n' | ./bstops
Error: <stdin>: line 3, column 1: key 'missing' not found.
(exit status 2)
```

## Tests

979 checks in `test_bstops`: key order on UTF-8 slices including U+E000 vs emoji and embedded
NUL, both variants through one shared contract plus every LL/RR/LR/RL rotation, the rotation
total formula, sorted and reverse-sorted 64-key AVL height, delete rotations, a 400-step
random AVL sequence checked against a sorted reference array with stored heights and balance
factors verified at every step, a 1500-node skewed plain tree built, traversed, dumped and
cleared iteratively, strict UTF-8 decoding with byte offsets, every line terminator, the
parser with code-point columns and every syntax error, the engine's outputs, counters and
runtime-error positions, the exact bytes of the stats and JSON renderers, and file reading
(missing file, directory).

```
$ make test
979 checks passed.
```
