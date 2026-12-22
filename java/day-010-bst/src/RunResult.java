import java.util.List;

/**
 * Day 10 — everything a finished run reports.
 *
 * @param variant             {@code plain} or {@code avl}
 * @param nodes               final node count
 * @param peakNodes           largest node count reached during the run
 * @param height              final tree height (0 when empty)
 * @param leaves              final leaf count (nodes without children)
 * @param operations          number of commands executed
 * @param inserts             number of insert commands executed
 * @param overwrites          number of inserts that replaced an existing value
 * @param deletes             number of successful delete commands
 * @param deletesLeaf         deletes of nodes with no children
 * @param deletesOneChild     deletes of nodes with one child
 * @param deletesTwoChildren  deletes of nodes with two children
 * @param lookups             number of search and contains commands
 * @param comparisons         total key-to-key comparisons
 * @param rotations           AVL only: basic single rotations, else null
 * @param ll                  AVL only: LL rebalance events, else null
 * @param rr                  AVL only: RR rebalance events, else null
 * @param lr                  AVL only: LR rebalance events, else null
 * @param rl                  AVL only: RL rebalance events, else null
 * @param keys                final keys in ascending code-point order
 * @param output              lines printed by output-producing commands, each ending in LF
 */
public record RunResult(String variant, int nodes, int peakNodes, int height, int leaves,
        int operations, int inserts, int overwrites, int deletes, int deletesLeaf,
        int deletesOneChild, int deletesTwoChildren, int lookups, int comparisons,
        Integer rotations, Integer ll, Integer rr, Integer lr, Integer rl, List<String> keys,
        String output) {
}
