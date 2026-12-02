# Greedy

`--algorithm greedy`, `columngenerationsolver::greedy(model, parameters)` (`include/columngenerationsolver/algorithms/greedy.hpp`, `src/algorithms/greedy.cpp`).

A diving heuristic (Sadykov et al., 2019): column generation is run, columns of the relaxation solution are fixed, and column generation is run again on the residual problem, until the relaxation solution is integer. It explores a single branch, never backtracks, and only needs a pricing solver: no branching rule.

## Fixed columns

Diving fixes columns through `Parameters::fixed_columns`, a list of (column, value) pairs (see [column generation](column_generation.md#model)): a fixed column is taken in the solution with this value, its cost becomes a constant, and the bounds of the rows become residual bounds. Fixing a column doesn't forbid the pricing solver from generating it again, so a column fixed to $v$ may end up with a value larger than $v$ in the solution: fixing is a lower bound on the value of the column.

## Algorithm

Each node (`number_of_nodes` counts them):
1. Run column generation with the columns fixed so far, warm-started from the columns of the previous relaxation solution, with the column pool of all the columns generated so far and the cuts active at the end of the previous node.
2. Stop if the relaxation is infeasible (`relaxation_solution_is_feasible` is `false`) or at the time limit.
3. If the relaxation solution is integer, it is a solution: stop.
4. Otherwise, try the rounded relaxation solution (each integer column rounded to the nearest integer, continuous columns kept) as a solution.
5. Fix each column of the relaxation solution to the floor of its value, if it is larger than its current fixed value.
6. If no column was fixed this way (all values are fractional below 1, or at their fixed value), fix a single column to the ceiling of its value: among the integer columns with a value larger than their fixed value and a positive ceiling, the one with the highest `Column::branching_priority`, then the closest to its ceiling (smallest $\lceil v \rceil - v$). If there is none, stop.

The search ends after a solution is found, so the algorithm returns at most one solution from the dive (plus those found by the rounding heuristic and the rounding of step 4 along the way).

## Bound

The bound is the one of the root node's column generation (the nodes below are restricted by the fixed columns, so their bounds are not valid for the problem). `root_relaxation_solution` and `root_cuts` give the relaxation solution and the active cuts at the end of the root node.

## Parameters

| Parameter | Description |
| --- | --- |
| `column_generation_parameters` | Parameters of the column generation of each node (LP solver, stabilization, ...) |
| `column_pool`, `initial_columns`, `initial_cuts` | Known columns, warm start of the root node |
| `internal_diving`, `rounding_heuristic`, `cutting_planes` | `Never`, `Initial` (root node only), or `Always` (every node) |

On the command line: `--internal-diving` and `--rounding-heuristic` (`never`, `initial`, `always`), `--linear-programming-solver`.

## References

* R. Sadykov, F. Vanderbeck, A. Pessoa, I. Tahiri and E. Uchoa (2019). Primal heuristics for branch and price: the assets of diving methods. *INFORMS Journal on Computing*, 31(2), 251–267. [doi:10.1287/ijoc.2018.0822](https://doi.org/10.1287/ijoc.2018.0822)
