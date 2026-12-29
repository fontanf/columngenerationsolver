#include "columngenerationsolver/algorithms/limited_discrepancy_search.hpp"

#include "columngenerationsolver/algorithm_formatter.hpp"

#include <cmath>
#include <set>

using namespace columngenerationsolver;

namespace
{

struct LimitedDiscrepancySearchNode
{
    /** Parent node. */
    std::shared_ptr<LimitedDiscrepancySearchNode> parent = nullptr;

    /** Relaxation solution. */
    std::shared_ptr<Solution> relaxation_solution;

    /**
     * Cuts active at this node: exactly this node's own
     * 'ColumnGenerationOutput::cuts' (already the full final active set,
     * self-contained), not a tree-wide pool. A cut separated on one branch
     * isn't necessarily relevant, let alone valid, on an unrelated branch
     * (e.g. a non-robust cut derived using this branch's fixed columns),
     * so only a node's own lineage should ever see it.
     */
    std::vector<std::shared_ptr<const Cut>> cuts;

    bool skip_relaxation = false;

    /**
     * Column branched on at this node, with the default branching; 'nullptr'
     * for the root and for the nodes of a branch defined by the
     * 'PricingSolver' (see 'branch').
     */
    std::shared_ptr<const Column> column = nullptr;

    /**
     * Branch of this node, if it was defined by the 'PricingSolver' (see
     * 'PricingSolver::limited_discrepancy_search_branches').
     */
    std::shared_ptr<const LimitedDiscrepancySearchBranch> branch = nullptr;

    /** Value on which the column is branched on. */
    Value value;

    /**
     * Boolean indicating if it is allowed to branch again on the same variable
     * in a descendent node.
     */
    bool tabu = false;

    /** Discrepancy of the node. */
    Value discrepancy = 0;

    /** Depth of the node. */
    ColIdx depth = 0;
};

}

const LimitedDiscrepancySearchOutput columngenerationsolver::limited_discrepancy_search(
        const Model& model,
        const LimitedDiscrepancySearchParameters& parameters)
{
    // Initial display.
    LimitedDiscrepancySearchOutput output(model);
    AlgorithmFormatter algorithm_formatter(
            model,
            parameters,
            output);
    algorithm_formatter.start("Limited discrepancy search");

    std::vector<std::shared_ptr<const Column>> column_pool = parameters.column_pool;

    ColumnHasher column_hasher(model);

    // Nodes
    auto comp = [](
            const std::shared_ptr<LimitedDiscrepancySearchNode>& node_1,
            const std::shared_ptr<LimitedDiscrepancySearchNode>& node_2)
    {
        if (node_1->discrepancy != node_2->discrepancy)
            return node_1->discrepancy < node_2->discrepancy;
        return node_1->depth > node_2->depth;
    };
    std::multiset<std::shared_ptr<LimitedDiscrepancySearchNode>, decltype(comp)> nodes(comp);

    // Root node.
    auto root = std::make_shared<LimitedDiscrepancySearchNode>();
    nodes.insert(root);

    std::shared_ptr<LimitedDiscrepancySearchNode> node = nullptr;
    std::shared_ptr<LimitedDiscrepancySearchNode> node_prev = nullptr;
    ColumnMap fixed_columns;
    std::unordered_set<std::shared_ptr<const Column>> tabu;
    std::vector<std::shared_ptr<const BranchingDecision>> branching_decisions;

    // Apply the decisions of a node: the column it fixes with the default
    // branching, or the branch defined by the 'PricingSolver'.
    auto apply_node = [&fixed_columns, &tabu, &branching_decisions](
            const LimitedDiscrepancySearchNode& node_tmp)
    {
        if (node_tmp.column != nullptr) {
            fixed_columns.max_column_value(node_tmp.column, node_tmp.value);
            if (node_tmp.tabu)
                tabu.insert(node_tmp.column);
        }
        if (node_tmp.branch != nullptr) {
            for (const auto& p: node_tmp.branch->fixed_columns)
                fixed_columns.max_column_value(p.first, p.second);
            for (const auto& branching_decision: node_tmp.branch->branching_decisions)
                branching_decisions.push_back(branching_decision);
        }
    };

    while (!nodes.empty()) {
        //std::cout << "nodes.size() " << nodes.size() << std::endl;

        // Check end.
        if (parameters.timer.needs_to_end())
            break;

        if (output.optimal())
            break;

        // Get node
        node_prev = node;
        node = *nodes.begin();
        nodes.erase(nodes.begin());

        // Check discrepancy limit.
        if (!parameters.continue_until_feasible
                || !output.solution.columns().empty()) {
            if (node->discrepancy > parameters.discrepancy_limit)
                break;
        }
        if (output.maximum_depth < node->depth - node->discrepancy)
            output.maximum_depth = node->depth - node->discrepancy;
        if (std::isfinite(parameters.automatic_stop_factor)
                && output.number_of_nodes >= parameters.automatic_stop_minimum_number_of_nodes
                && output.number_of_nodes > parameters.automatic_stop_factor * output.maximum_depth) {
            break;
        }

        // Compute fixed_columns and tabu.
        if (node->parent != nullptr
                && node_prev == node->parent) {
            apply_node(*node);
        } else {
            fixed_columns = ColumnMap();
            tabu.clear();
            branching_decisions.clear();
            for (auto node_tmp = node;
                    node_tmp->parent != NULL;
                    node_tmp = node_tmp->parent) {
                apply_node(*node_tmp);
            }
        }

        // Update output statistics.
        output.number_of_nodes++;
        output.maximum_discrepancy = (std::max)(
                output.maximum_discrepancy,
                node->discrepancy);

        if (node->parent != nullptr) {
            //std::cout
            //    << "t " << parameters.timer.elapsed_time()
            //    << " node " << output.number_of_nodes
            //    << " / " << nodes.size()
            //    << " disc " << node->discrepancy
            //    << " depth " << node->depth
            //    << " value " << node->value
            //    << std::endl;
            //std::cout << " col " << *node->column << std::endl;
        }

        if (node->skip_relaxation) {

            node->relaxation_solution = node->parent->relaxation_solution;
            node->cuts = node->parent->cuts;

        } else {

            // Run column generation
            ColumnGenerationParameters column_generation_parameters
                = parameters.column_generation_parameters;
            column_generation_parameters.timer = parameters.timer;
            column_generation_parameters.verbosity_level = 0;
            column_generation_parameters.internal_diving = node_activation(
                    parameters.internal_diving, node->depth == 0);
            column_generation_parameters.cutting_planes = node_activation(
                    parameters.cutting_planes, node->depth == 0);
            column_generation_parameters.rounding_heuristic = node_activation(
                    parameters.rounding_heuristic, node->depth == 0);
            Counter maximum_number_of_cutting_plane_iterations = (node->depth == 0)?
                parameters.maximum_number_of_root_cutting_plane_iterations:
                parameters.maximum_number_of_node_cutting_plane_iterations;
            if (maximum_number_of_cutting_plane_iterations >= 0) {
                column_generation_parameters.maximum_number_of_cutting_plane_iterations
                    = maximum_number_of_cutting_plane_iterations;
            }
            // The dual pricing is only called at the root node: the bound of
            // the search is the one of the root node, and the other nodes are
            // pruned on their relaxation (see 'bound').
            if (node->depth > 0)
                column_generation_parameters.dual_pricing = false;
            column_generation_parameters.new_solution_callback = [&algorithm_formatter](
                    const Output& cg_output)
            {
                algorithm_formatter.update_solution(cg_output.solution);
            };
            if (node->depth == 0) {
                algorithm_formatter.print_column_generation_header();
                column_generation_parameters.iteration_callback = [&algorithm_formatter](
                        const ColumnGenerationOutput& cg_output)
                {
                    algorithm_formatter.print_column_generation_iteration(
                            cg_output.number_of_column_generation_iterations,
                            cg_output.number_of_columns_in_linear_subproblem,
                            cg_output.relaxation_solution_value,
                            cg_output.bound);
                };
                column_generation_parameters.phase_callback = [&algorithm_formatter](
                        bool solve_feasibility)
                {
                    algorithm_formatter.print_column_generation_phase_header(solve_feasibility);
                };
                column_generation_parameters.cutting_plane_callback = [&algorithm_formatter](
                        Counter cutting_plane_iteration)
                {
                    algorithm_formatter.print_column_generation_cutting_plane_header(cutting_plane_iteration);
                };
                column_generation_parameters.new_bound_callback = [&algorithm_formatter](
                        const Output& cg_output)
                {
                    algorithm_formatter.update_bound(cg_output.bound);
                };
            }
            if (node->parent == nullptr) {
                column_generation_parameters.initial_columns = parameters.initial_columns;
            } else {
                for (const auto& p: node->parent->relaxation_solution->columns()) {
                    bool ok = true;
                    for (const auto& column: model.static_columns)
                        if (p.first.get() == column.get())
                            ok = false;
                    if (!ok)
                        continue;
                    column_generation_parameters.initial_columns.push_back(p.first);
                }
            }
            column_generation_parameters.column_pool = column_pool;
            column_generation_parameters.initial_cuts = (node->parent == nullptr)?
                parameters.initial_cuts:
                node->parent->cuts;
            column_generation_parameters.fixed_columns = fixed_columns.columns();
            column_generation_parameters.tabu = tabu;
            column_generation_parameters.branching_decisions = branching_decisions;

            // Objective cutoff of the node: the cutoff given by the caller,
            // or the value of the best solution found by the search if it is
            // better and 'bound' is enabled.
            Value node_objective_cutoff = parameters.objective_cutoff;
            if (parameters.bound && output.solution.feasible()) {
                Value value = output.solution.objective_value();
                if (node_objective_cutoff == std::numeric_limits<Value>::infinity()) {
                    node_objective_cutoff = value;
                } else if (model.objective_sense == optimizationtools::ObjectiveDirection::Minimize) {
                    node_objective_cutoff = (std::min)(node_objective_cutoff, value);
                } else {
                    node_objective_cutoff = (std::max)(node_objective_cutoff, value);
                }
            }
            column_generation_parameters.objective_cutoff = node_objective_cutoff;

            // Solve.
            // 'cg_output.time' isn't usable here: 'Timer::elapsed_time'
            // is cumulative since the timer was constructed (shared down
            // from 'parameters.timer' into every node's call), not
            // per-call -- so this call is timed directly instead, to
            // learn whether time missing from the four timers below is
            // spent inside 'column_generation()' itself or in this
            // function's own per-node overhead around it.
            auto start_column_generation = std::chrono::high_resolution_clock::now();
            auto cg_output = column_generation(
                    model,
                    column_generation_parameters);
            auto end_column_generation = std::chrono::high_resolution_clock::now();
            output.time_column_generation += std::chrono::duration_cast<std::chrono::duration<double>>(
                    end_column_generation - start_column_generation).count();

            // Update output statistics.
            output.time_lpsolve += cg_output.time_lpsolve;
            output.time_pricing += cg_output.time_pricing;
            output.time_dual_pricing += cg_output.time_dual_pricing;
            output.time_intensified_pricing += cg_output.time_intensified_pricing;
            output.number_of_intensified_pricings += cg_output.number_of_intensified_pricings;
            output.time_column_pool_search += cg_output.time_column_pool_search;
            output.time_lp_construction += cg_output.time_lp_construction;
            output.time_column_addition += cg_output.time_column_addition;
            output.time_dummy_free_verification += cg_output.time_dummy_free_verification;
            output.time_separation += cg_output.time_separation;
            output.time_rounding_heuristic += cg_output.time_rounding_heuristic;
            output.number_of_column_generation_iterations += cg_output.number_of_column_generation_iterations;
            output.columns.insert(
                    output.columns.end(),
                    cg_output.columns.begin(),
                    cg_output.columns.end());
            column_pool.insert(
                    column_pool.end(),
                    cg_output.columns.begin(),
                    cg_output.columns.end());
            node->cuts = cg_output.cuts;

            //std::cout << "bound " << cg_output.solution_value << std::endl;
            if (parameters.timer.needs_to_end())
                break;

            if (node->depth == 0) {
                algorithm_formatter.print_limited_discrepancy_search_header();
                // 'new_bound_callback' above already streamed the bound as
                // column generation improved it; just record the final
                // relaxation solution here.
                output.relaxation_solution = cg_output.relaxation_solution;
                output.root_relaxation_solution = cg_output.relaxation_solution;
                output.root_cuts = cg_output.cuts;
            }
            if (!cg_output.relaxation_solution_is_feasible) {
                // Infeasible: prune, no children. Still worth a log line
                // (rather than vanishing silently) so the tree search's
                // progress reflects every node it actually visited, not
                // just the ones that produced a relaxation to branch on.
                // 'relaxation' has no meaningful value here (no feasible
                // point to report), so print the sense-aware infinity
                // that means "none" elsewhere in this codebase.
                algorithm_formatter.print_limited_discrepancy_search_iteration(
                        output.number_of_nodes,
                        node->depth,
                        node->discrepancy,
                        (model.objective_sense == optimizationtools::ObjectiveDirection::Minimize)?
                        std::numeric_limits<Value>::infinity():
                        -std::numeric_limits<Value>::infinity());
                continue;
            }

            //for (auto p: cg_output.relaxation_solution.columns()) {
            //    std::cout << "- " << *p.first << std::endl
            //        << "  value " << p.second << std::endl;
            //}

            // Check bound: prune the node if its bound or the value of its
            // relaxation reaches the cutoff of the node.
            if (node_objective_cutoff != std::numeric_limits<Value>::infinity()) {
                if (model.objective_sense == optimizationtools::ObjectiveDirection::Minimize
                        && (node_objective_cutoff <= cg_output.relaxation_solution.objective_value() + FFOT_TOL
                            || node_objective_cutoff <= cg_output.bound + FFOT_TOL)) {
                    continue;
                }
                if (model.objective_sense == optimizationtools::ObjectiveDirection::Maximize
                        && (node_objective_cutoff >= cg_output.relaxation_solution.objective_value() - FFOT_TOL
                            || node_objective_cutoff >= cg_output.bound - FFOT_TOL)) {
                    continue;
                }
            }

            // If the relaxation is (integer) feasible, save the solution and stop.
            if (cg_output.relaxation_solution.feasible()) {
                algorithm_formatter.update_solution(cg_output.relaxation_solution);
                algorithm_formatter.print_limited_discrepancy_search_iteration(
                        output.number_of_nodes,
                        node->depth,
                        node->discrepancy,
                        cg_output.relaxation_solution.objective_value());
                continue;
            }

            // Try floored solution.
            SolutionBuilder floored_solution_builder;
            floored_solution_builder.set_model(model);
            for (auto p: cg_output.relaxation_solution.columns()) {
                if (p.first->type == VariableType::Continuous) {
                    floored_solution_builder.add_column(p.first, p.second);
                } else {
                    Value value = std::floor(p.second + 1e-6);
                    if (value != 0)
                        floored_solution_builder.add_column(p.first, value);
                }
            }
            Solution floored_solution = floored_solution_builder.build();
            if (floored_solution.feasible())
                algorithm_formatter.update_solution(floored_solution);

            // Try rounded solution.
            SolutionBuilder rounded_solution_builder;
            rounded_solution_builder.set_model(model);
            for (auto p: cg_output.relaxation_solution.columns()) {
                if (p.first->type == VariableType::Continuous) {
                    rounded_solution_builder.add_column(p.first, p.second);
                } else {
                    if (std::round(p.second) != 0)
                        rounded_solution_builder.add_column(p.first, std::round(p.second));
                }
            }
            Solution rounded_solution = rounded_solution_builder.build();
            if (rounded_solution.feasible())
                algorithm_formatter.update_solution(rounded_solution);

            // Update node relaxation solution.
            node->relaxation_solution = std::shared_ptr<Solution>(new Solution(cg_output.relaxation_solution));

        }

        algorithm_formatter.print_limited_discrepancy_search_iteration(
                output.number_of_nodes,
                node->depth,
                node->discrepancy,
                node->relaxation_solution->objective_value());

        //std::cout << "fc";
        //for (auto p: fixed_columns.columns())
        //    std::cout << " " << *(p.first) << " " << p.second << ";";
        //std::cout << std::endl;

        // Branches defined by the 'PricingSolver', if any.
        {
            std::vector<LimitedDiscrepancySearchBranch> branches
                = model.pricing_solver->limited_discrepancy_search_branches(
                        *node->relaxation_solution,
                        fixed_columns.columns(),
                        branching_decisions);
            if (!branches.empty()) {
                for (Counter branch_pos = 0;
                        branch_pos < (Counter)branches.size();
                        ++branch_pos) {
                    auto child = std::make_shared<LimitedDiscrepancySearchNode>();
                    child->parent = node;
                    child->branch = std::make_shared<const LimitedDiscrepancySearchBranch>(
                            std::move(branches[branch_pos]));
                    child->skip_relaxation = false;
                    child->discrepancy = node->discrepancy + branch_pos;
                    child->depth = node->depth + 1;
                    nodes.insert(child);
                }
                continue;
            }
        }

        // Compute next column to branch on.
        std::shared_ptr<const Column> column_best = nullptr;
        Value value_best = -1;
        Value value_frac_best = -1;
        Value diff_best = -1;
        ColIdx n = 0;
        for (auto p: node->relaxation_solution->columns()) {
            const std::shared_ptr<const Column>& column = p.first;
            Value value = p.second;

            // Don't branch on continuous variables.
            if (p.first->type == VariableType::Continuous)
                continue;

            // Don't branch on a column which has already been branched on.
            if (tabu.find(column) != tabu.end())
                continue;

            // Don't branch on a column which is at (or below) its fixed
            // value: the relaxation gives no support for increasing it. The
            // fixed columns stay in the relaxation solution at their fixed
            // value, so without this check, a column with a higher
            // 'branching_priority' than the fractional columns would be
            // branched on again and again, with increasing values.
            if (value <= fixed_columns.get_column_value(column, 0) + FFOT_TOL)
                continue;

            Value main_branch_value = std::floor(value);
            if (main_branch_value <= fixed_columns.get_column_value(column, 0)) {
                main_branch_value = fixed_columns.get_column_value(column, 0) + 1;
            } else {
                n++;
            }
            // 'diff' might be negative.
            Value diff = main_branch_value - value;

            if (column_best == nullptr
                    || column_best->branching_priority < column->branching_priority
                    || (column_best->branching_priority == column->branching_priority
                        && diff_best > diff)) {
                column_best = column;
                value_best = main_branch_value;
                value_frac_best = value;
                diff_best = diff;
            }
        }
        //std::cout
        //    //<< "column_best " << column_best
        //    << " value_frac_best " << value_frac_best
        //    << " value_best " << value_best
        //    << " diff_best " << diff_best
        //    << std::endl;
        if (column_best == nullptr) {
            //std::cout << "No column to branch on." << std::endl;
            continue;
        }

        // Whether fixing 'column_best' to 'value_best' still leaves room
        // for at least one copy of every column currently in the
        // relaxation solution. A single fix is "safe" relative to its own
        // immediate parent (the parent's own witnessed value already
        // satisfies the new floor), but that says nothing about whether it
        // starves some *other*, already-used column of the row capacity it
        // needs -- and 'n >= 2' alone doesn't check that. Skipping the
        // re-solve on a fix that already breaks this is what lets the
        // resulting infeasibility go undetected for many further levels,
        // until some much later node's own reconstruction fails outright
        // instead of being caught here, immediately, when it happens.
        bool skip_relaxation_ok = (n >= 2);
        if (skip_relaxation_ok) {
            std::vector<Value> hypothetical_row_values(model.rows.size(), 0.0);
            bool column_best_already_fixed = false;
            for (const auto& p: fixed_columns.columns()) {
                if (p.first.get() == column_best.get())
                    column_best_already_fixed = true;
                Value v = (p.first.get() == column_best.get())? value_best: p.second;
                for (const LinearTerm& element: p.first->elements)
                    hypothetical_row_values[element.row] += v * element.coefficient;
            }
            if (!column_best_already_fixed) {
                for (const LinearTerm& element: column_best->elements)
                    hypothetical_row_values[element.row] += value_best * element.coefficient;
            }
            // The fixed columns alone must not exceed the upper bound of a
            // row whose coefficients are all non-negative (for example
            // 'column_best' fixed to a value larger than the upper bound of
            // one of its rows): the relaxation would be infeasible.
            for (RowIdx row_id = 0;
                    row_id < (RowIdx)model.rows.size();
                    ++row_id) {
                if (model.rows[row_id].coefficient_lower_bound >= 0
                        && hypothetical_row_values[row_id]
                        > model.rows[row_id].upper_bound + FFOT_TOL) {
                    skip_relaxation_ok = false;
                    break;
                }
            }
            for (const auto& p: node->relaxation_solution->columns()) {
                if (std::abs(std::round(p.second) - p.second) < 1e-6)
                    continue;
                for (const LinearTerm& element: p.first->elements) {
                    if (model.rows[element.row].coefficient_lower_bound >= 0
                            && hypothetical_row_values[element.row] + element.coefficient
                            > model.rows[element.row].upper_bound + FFOT_TOL) {
                        skip_relaxation_ok = false;
                        break;
                    }
                }
                if (!skip_relaxation_ok)
                    break;
            }
        }

        // Create child nodes and add them to the queue.
        auto child_1 = std::make_shared<LimitedDiscrepancySearchNode>();
        child_1->parent = node;
        child_1->column = column_best;
        child_1->skip_relaxation = skip_relaxation_ok;
        child_1->value = value_best;
        child_1->tabu = false;
        child_1->discrepancy = node->discrepancy;
        child_1->depth = node->depth + 1;
        nodes.insert(child_1);

        // value_best >= fixed_lower_bound + 1 always (see computation above),
        // so value_best - 1 >= fixed_lower_bound: no guard needed here.
        auto child_2 = std::make_shared<LimitedDiscrepancySearchNode>();
        child_2->parent = node;
        child_2->column = column_best;
        child_2->skip_relaxation = false;
        child_2->value = value_best - 1;
        child_2->tabu = true;
        child_2->discrepancy = node->discrepancy + 1;
        child_2->depth = node->depth + 1;
        nodes.insert(child_2);

        if (value_best - 2 >= fixed_columns.get_column_value(column_best, 0)) {
            auto child_3 = std::make_shared<LimitedDiscrepancySearchNode>();
            child_3->parent = node;
            child_3->column = column_best;
            child_3->skip_relaxation = false;
            child_3->value = value_best - 2;
            child_3->tabu = true;
            child_3->discrepancy = node->discrepancy + 2;
            child_3->depth = node->depth + 1;
            nodes.insert(child_3);
        }

        if (value_best - 3 >= fixed_columns.get_column_value(column_best, 0)) {
            auto child_4 = std::make_shared<LimitedDiscrepancySearchNode>();
            child_4->parent = node;
            child_4->column = column_best;
            child_4->skip_relaxation = false;
            child_4->value = value_best - 3;
            child_4->tabu = true;
            child_4->discrepancy = node->discrepancy + 3;
            child_4->depth = node->depth + 1;
            nodes.insert(child_4);
        }
    }

    algorithm_formatter.end();
    return output;
}
