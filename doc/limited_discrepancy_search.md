# Limited discrepancy search

`--algorithm limited-discrepancy-search`, `columngenerationsolver::limited_discrepancy_search(model, parameters)` (`include/columngenerationsolver/algorithms/limited_discrepancy_search.hpp`, `src/algorithms/limited_discrepancy_search.cpp`).

A diving heuristic with backtracking (the "diving with limited discrepancy" of Sadykov et al., 2019): a tree search that branches on columns, explores first the branch suggested by the relaxation (the dive of [greedy](greedy.md)), then the branches that deviate the least from it. Like `greedy`, it only needs a pricing solver: no branching rule. It is a heuristic: branching on columns doesn't partition the search space, so the tree search doesn't prove optimality (except when a solution reaches the root bound).

## Branching

A node is defined by the columns fixed on the path from the root (see [greedy](greedy.md#fixed-columns): fixing a column to $v$ means that its value is at least $v$) and by a set of tabu columns (`ColumnGenerationParameters::tabu`): columns that the column generation of the node never adds to the LP. A column fixed to $v$ and tabu has value exactly $v$.

Each node is solved by column generation, warm-started from the columns of the relaxation solution of its parent, with the column pool of all the columns generated so far, and the cuts active at the end of its parent (cuts are not shared between branches, since a cut separated on one branch may not be valid on another). The [dual pricing](column_generation.md#dual-pricing) is only called at the root node: the bound of the search is the one of the root node, and the other nodes are pruned on their relaxation, so a proof of infeasibility or a bound reaching the cutoff isn't worth its cost there. Then:
* if the relaxation is infeasible, the node is pruned;
* if the node can't contain a solution better than the cutoff (see Pruning), it is pruned;
* if the relaxation solution is integer, it is a solution, and the node has no children;
* otherwise, the floored and the rounded relaxation solutions are tried as solutions, and the node is branched on.

The column to branch on is chosen among the integer columns of the relaxation solution which are not tabu and whose value $v$ is larger than their fixed value $f$ (0 if not fixed). Its main branch value is $b = \lfloor v \rfloor$, or $f + 1$ if $\lfloor v \rfloor \le f$. The column with the highest `Column::branching_priority` is chosen, then the one with the smallest $b - v$, i.e. preferably a column with $\lfloor v \rfloor > f$ and the largest fractional part.

The children fix the column to:
1. $b$, not tabu (the column can still be generated again): the main branch, with the same discrepancy as the node;
2. $b - 1$, tabu: discrepancy $+1$;
3. $b - 2$, tabu, if $b - 2 \ge f$: discrepancy $+2$;
4. $b - 3$, tabu, if $b - 3 \ge f$: discrepancy $+3$.

Each node also has a second discrepancy, the sum along its path of the distance between the fixed value and the relaxation value: $b - v$ if positive for the main branch, $v - (b - k)$ for the child that fixes $b - k$.

### Skipping the relaxation of the main branch

The main child of a node reuses the relaxation solution of its parent, without running column generation, when at least two columns of the parent relaxation solution have $\lfloor v \rfloor > f$ (so that the next column to branch on is still taken from the same relaxation), and when the fixed columns, after the new fixing, still leave room for one more unit of each fractional column of the relaxation in every row with non-negative coefficients (otherwise the infeasibility of the node would only be detected many levels below). This fixes several columns of the same relaxation in a row, as `greedy` does, at the cost of one node each.

## Node selection

Nodes are explored:
* first, the nodes of discrepancy at most 1, by increasing discrepancy, deepest first: the dive, then all the nodes that deviate once from it;
* then, the other nodes, by increasing second discrepancy, deepest first.

The search stops:
* when the queue is empty;
* at the first node whose discrepancy exceeds `discrepancy_limit` (with `continue_until_feasible`, only once a solution has been found);
* with a finite `automatic_stop_factor`, once at least `automatic_stop_minimum_number_of_nodes` nodes have been explored and more than `automatic_stop_factor` times the maximum depth reached, where the depth of a node is counted as its depth minus its discrepancy (the length of the dive it belongs to). With a factor of at least 1, the first dive always reaches a leaf. Increasing the factor between successive calls restarts the search with a larger node limit;
* when the solution reaches the bound of the root node (optimal);
* at the time limit.

The fixed columns and the tabu columns of a node are updated incrementally when it is a child of the previous node, and rebuilt from its path otherwise.

## Pruning

The cutoff of a node is `objective_cutoff` (e.g. the value of a solution found elsewhere by the caller) or, with `bound`, the value of the best solution found by the search if it is better. It is given to the column generation of the node (`ColumnGenerationParameters::objective_cutoff`), which stops as soon as its bound reaches it, and the node is pruned if its bound or the value of its relaxation reaches it (pruning on the value of the relaxation is a heuristic choice, since the relaxation of a node isn't a bound when it is not solved to optimality, e.g. with a heuristic pricing).

## Bound

The bound is the one of the root node's column generation. `root_relaxation_solution` and `root_cuts` give the relaxation solution and the active cuts at the end of the root node.

## Parameters

| Parameter | Default | Description |
| --- | --- | --- |
| `discrepancy_limit` | $+\infty$ | Maximum discrepancy |
| `automatic_stop_factor` | $+\infty$ (none) | See Node selection |
| `automatic_stop_minimum_number_of_nodes` | 64 | See Node selection |
| `continue_until_feasible` | false | Ignore `discrepancy_limit` until a solution is found |
| `bound` | false | Prune the nodes which can't improve the best solution found by the search |
| `objective_cutoff` | $+\infty$ (none) | Prune the nodes which can't contain a solution strictly better than this value |
| `maximum_number_of_root_cutting_plane_iterations` | -1 | Maximum number of cutting-plane iterations of the column generation of the root node; if negative, the one of `column_generation_parameters` |
| `maximum_number_of_node_cutting_plane_iterations` | -1 | Maximum number of cutting-plane iterations of the column generation of the other nodes; if negative, the one of `column_generation_parameters`. The bound is the one of the root node, and the other nodes start from the cuts of their parent: a few cutting-plane iterations keep their relaxation close to the one with all the cuts, which guides the search, while more iterations mostly make each node more expensive |
| `column_generation_parameters` | | Parameters of the column generation of each node |
| `column_pool`, `initial_columns`, `initial_cuts` | empty | Known columns, warm start of the root node |
| `internal_diving`, `rounding_heuristic`, `cutting_planes` | Never | `Never`, `Initial` (root node only), or `Always` (every node) |

On the command line: `--discrepancy-limit`, `--automatic-stop-factor`, `--internal-diving`, `--rounding-heuristic`, `--linear-programming-solver`.

## Output

* `number_of_nodes`, `maximum_depth` (depth minus discrepancy, see Node selection), `maximum_discrepancy`.
* `root_relaxation_solution`, `root_cuts`.
* The times of the LP, of the pricing, of the separation... summed over the nodes, and `time_column_generation`, the total time spent in column generation.

## References

* W. D. Harvey and M. L. Ginsberg (1995). Limited discrepancy search. *Proceedings of the 14th International Joint Conference on Artificial Intelligence (IJCAI)*, 607–613.
* R. Sadykov, F. Vanderbeck, A. Pessoa, I. Tahiri and E. Uchoa (2019). Primal heuristics for branch and price: the assets of diving methods. *INFORMS Journal on Computing*, 31(2), 251–267. [doi:10.1287/ijoc.2018.0822](https://doi.org/10.1287/ijoc.2018.0822)
