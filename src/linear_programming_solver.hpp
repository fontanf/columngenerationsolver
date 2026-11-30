#pragma once

#include "columngenerationsolver/commons.hpp"

#include <cmath>

#if CLP_FOUND
#include <coin/ClpSimplex.hpp>
#endif

#if HIGHS_FOUND
#include <Highs.h>
#endif

#if CPLEX_FOUND
#include <ilcplex/ilocplex.h>
#endif

#if XPRESS_FOUND
#include <xprs.h>
#endif

#if KNITRO_FOUND
extern "C"
{
#include <knitro.h>
}
#endif

namespace columngenerationsolver
{

class LinearProgrammingSolver
{
public:
    virtual ~LinearProgrammingSolver() { }
    virtual void add_column(
            const std::vector<RowIdx>& row_indices,
            const std::vector<Value>& row_coefficients,
            Value objective_coefficient,
            Value lower_bound,
            Value upper_bound)
    {
        add_columns(
                {row_indices},
                {row_coefficients},
                {objective_coefficient},
                {lower_bound},
                {upper_bound});
    }
    virtual void add_columns(
            const std::vector<std::vector<RowIdx>>& row_indices,
            const std::vector<std::vector<Value>>& row_coefficients,
            const std::vector<Value>& objective_coefficient,
            const std::vector<Value>& lower_bound,
            const std::vector<Value>& upper_bound) = 0;
    virtual void solve() = 0;
    /**
     * Time limit of the next 'solve()' calls, in seconds (nonnegative,
     * infinite for no time limit).
     */
    virtual void set_time_limit(double time_limit) = 0;
    /** 'true' iff the last 'solve()' proved the LP infeasible. */
    virtual bool infeasible() const = 0;
    /**
     * 'true' iff the last 'solve()' found an optimal solution (not, for
     * example, after reaching a limit or ending with an unknown status).
     */
    virtual bool optimal() const = 0;
    virtual Value objective() const = 0;
    virtual Value dual(RowIdx row) const = 0;
    virtual Value primal(ColIdx col) const = 0;
};

/**
 * Build a 'LinearProgrammingSolver' of the requested backend over the given
 * row bounds -- the same selection logic 'run_column_generation_attempt()'
 * needs both for its main master LP and for the smaller LP it verifies a
 * dummy-free relaxation against, factored out here so the two don't drift
 * apart.
 */
std::unique_ptr<LinearProgrammingSolver> make_linear_programming_solver(
        SolverName solver_name,
        optimizationtools::ObjectiveDirection objective_sense,
        const std::vector<Value>& row_lower_bounds,
        const std::vector<Value>& row_upper_bounds);

#if CLP_FOUND

class LinearProgrammingSolverClp: public LinearProgrammingSolver
{

public:

    LinearProgrammingSolverClp(
            optimizationtools::ObjectiveDirection objective_sense,
            const std::vector<Value>& row_lower_bounds,
            const std::vector<Value>& row_upper_bounds)
    {
        model_.messageHandler()->setLogLevel(0);
        //model_.setLogLevel(99);
        model_.setDualTolerance(1e-9);
        if (objective_sense == optimizationtools::ObjectiveDirection::Minimize) {
            model_.setOptimizationDirection(1);
        } else {
            model_.setOptimizationDirection(-1);
        }
        std::vector<double> clp_lower_bounds(row_lower_bounds.size());
        std::vector<double> clp_upper_bounds(row_upper_bounds.size());
        for (RowIdx row_id = 0;
                row_id < (RowIdx)row_lower_bounds.size();
                ++row_id) {
            clp_lower_bounds[row_id] = (row_lower_bounds[row_id] != -std::numeric_limits<Value>::infinity())? row_lower_bounds[row_id]: -COIN_DBL_MAX;
            clp_upper_bounds[row_id] = (row_upper_bounds[row_id] != +std::numeric_limits<Value>::infinity())? row_upper_bounds[row_id]: +COIN_DBL_MAX;
        }
        model_.addRows(
                row_lower_bounds.size(),
                clp_lower_bounds.data(),
                clp_upper_bounds.data(),
                NULL, NULL, NULL);
    }

    virtual ~LinearProgrammingSolverClp() { }

    void add_columns(
            const std::vector<std::vector<RowIdx>>& row_indices,
            const std::vector<std::vector<Value>>& row_coefficients,
            const std::vector<Value>& objective_coefficients,
            const std::vector<Value>& lower_bounds,
            const std::vector<Value>& upper_bounds)
    {
        std::vector<double> clp_lower_bounds(lower_bounds.size());
        std::vector<double> clp_upper_bounds(upper_bounds.size());
        std::vector<double> clp_objective(objective_coefficients.size());
        std::vector<CoinBigIndex> clp_column_starts(row_indices.size() + 1);
        RowIdx number_of_elements = 0;
        for (const auto& e: row_coefficients)
            number_of_elements += e.size();
        std::vector<int> clp_column_rows(number_of_elements);
        std::vector<double> clp_column_elements(number_of_elements);

        RowIdx pos = 0;
        for (ColIdx col = 0; col < (ColIdx)row_indices.size(); ++col) {
            clp_lower_bounds[col] = ((lower_bounds[col] != -std::numeric_limits<Value>::infinity())? lower_bounds[col]: -COIN_DBL_MAX);
            clp_upper_bounds[col] = ((upper_bounds[col] != +std::numeric_limits<Value>::infinity())? upper_bounds[col]: +COIN_DBL_MAX);
            clp_objective[col] = objective_coefficients[col];
            clp_column_starts[col] = pos;
            for (RowIdx row = 0; row < (RowIdx)row_indices[col].size(); ++row) {
                clp_column_rows[pos] = row_indices[col][row];
                clp_column_elements[pos] = row_coefficients[col][row];
                pos++;
            }
        }
        clp_column_starts[row_indices.size()] = pos;

        model_.addColumns(
                row_indices.size(),
                clp_lower_bounds.data(),
                clp_upper_bounds.data(),
                clp_objective.data(),
                clp_column_starts.data(),
                clp_column_rows.data(),
                clp_column_elements.data());
    }

    void solve()
    {
        //model_.writeLp("output");
        model_.primal();
    }

    void set_time_limit(double time_limit)
    {
        if (std::isfinite(time_limit))
            model_.setMaximumWallSeconds(time_limit);
    }

    bool infeasible() const { return model_.isProvenPrimalInfeasible(); }

    bool optimal() const { return model_.isProvenOptimal(); }

    Value objective() const { return model_.objectiveValue(); }
    Value dual(RowIdx row) const { return model_.dualRowSolution()[row]; }
    Value primal(ColIdx col) const { return model_.getColSolution()[col]; }

private:

    ClpSimplex model_;

};

#endif

#if HIGHS_FOUND

class LinearProgrammingSolverHighs: public LinearProgrammingSolver
{

public:

    LinearProgrammingSolverHighs(
            optimizationtools::ObjectiveDirection objective_sense,
            const std::vector<Value>& row_lower_bounds,
            const std::vector<Value>& row_upper_bounds)
    {
        // Reduce printout.
        model_.setOptionValue("log_to_console", false);
        model_.setOptionValue("simplex_strategy", 4);
        model_.setOptionValue("dual_feasibility_tolerance", 1e-9);
        // The primal simplex (strategy 4) is serial: a HiGHS thread pool gives it
        // nothing, yet each thread that solves an LP would start one of half the
        // hardware threads and detach its workers when it exits (a use-after-free
        // on glibc < 2.43, sourceware BZ #19951). One thread starts no workers.
        model_.setOptionValue("threads", 1);

        if (objective_sense == optimizationtools::ObjectiveDirection::Minimize) {
            model_.changeObjectiveSense(ObjSense::kMinimize);
        } else {
            model_.changeObjectiveSense(ObjSense::kMaximize);
        }
        std::vector<double> highs_lower_bounds(row_lower_bounds.size());
        std::vector<double> highs_upper_bounds(row_upper_bounds.size());
        for (RowIdx row_id = 0;
                row_id < (RowIdx)row_lower_bounds.size();
                ++row_id) {
            highs_lower_bounds[row_id] = (row_lower_bounds[row_id] != -std::numeric_limits<Value>::infinity())? row_lower_bounds[row_id]: -1.0e30;
            highs_upper_bounds[row_id] = (row_upper_bounds[row_id] != +std::numeric_limits<Value>::infinity())? row_upper_bounds[row_id]: +1.0e30;
        }
        model_.addRows(
                row_lower_bounds.size(),
                highs_lower_bounds.data(),
                highs_upper_bounds.data(),
                0, NULL, NULL, NULL);
    }

    virtual ~LinearProgrammingSolverHighs() { }

    void add_columns(
            const std::vector<std::vector<RowIdx>>& row_indices,
            const std::vector<std::vector<Value>>& row_coefficients,
            const std::vector<Value>& objective_coefficients,
            const std::vector<Value>& lower_bounds,
            const std::vector<Value>& upper_bounds)
    {
        std::vector<double> highs_lower_bounds(lower_bounds.size());
        std::vector<double> highs_upper_bounds(upper_bounds.size());
        std::vector<double> highs_objective(objective_coefficients.size());
        std::vector<HighsInt> highs_column_starts(row_indices.size() + 1);
        RowIdx number_of_elements = 0;
        for (const auto& e: row_coefficients)
            number_of_elements += e.size();
        std::vector<int> highs_column_rows(number_of_elements);
        std::vector<double> highs_column_elements(number_of_elements);

        RowIdx pos = 0;
        for (ColIdx col = 0; col < (ColIdx)row_indices.size(); ++col) {
            highs_lower_bounds[col] = ((lower_bounds[col] != -std::numeric_limits<Value>::infinity())? lower_bounds[col]: -1.0e30);
            highs_upper_bounds[col] = ((upper_bounds[col] != +std::numeric_limits<Value>::infinity())? upper_bounds[col]: +1.0e30);
            highs_objective[col] = objective_coefficients[col];
            highs_column_starts[col] = pos;
            for (RowIdx row = 0; row < (RowIdx)row_indices[col].size(); ++row) {
                highs_column_rows[pos] = row_indices[col][row];
                highs_column_elements[pos] = row_coefficients[col][row];
                pos++;
            }
        }
        highs_column_starts[row_indices.size()] = pos;

        model_.addCols(
                row_indices.size(),
                highs_objective.data(),
                highs_lower_bounds.data(),
                highs_upper_bounds.data(),
                number_of_elements,
                highs_column_starts.data(),
                highs_column_rows.data(),
                highs_column_elements.data());
    }

    void solve()
    {
        //model_.writeLp("output");
        // HiGHS returns an error without solving, for example when the
        // calling thread already holds a HiGHS scheduler with a number of
        // threads other than 1 (see the 'threads' option above). The
        // solution would then be stale, so fail instead of reading it.
        // The primal simplex on the presolved LP can cycle (more than 500000
        // iterations on an LP with 361 rows of parallelschedulingsolver's
        // branch-and-price, solved in 264 iterations without presolve, the
        // presolve otherwise making the solves of this branch-and-price up
        // to 4 times faster): beyond an iteration limit, the LP is solved
        // again from scratch without presolve.
        model_.setOptionValue("simplex_iteration_limit", simplex_iteration_limit_);
        HighsStatus status = model_.run();
        if (status != HighsStatus::kError
                && model_.getModelStatus() == HighsModelStatus::kIterationLimit) {
            model_.setOptionValue("simplex_iteration_limit", kHighsIInf);
            model_.setOptionValue("presolve", "off");
            model_.clearSolver();
            status = model_.run();
            model_.setOptionValue("presolve", "choose");
        }
        if (status == HighsStatus::kError) {
            throw std::runtime_error(
                    "columngenerationsolver::LinearProgrammingSolverHighs::solve: "
                    "HiGHS returned an error; model status: "
                    + model_.modelStatusToString(model_.getModelStatus()) + ".");
        }
    }

    void set_time_limit(double time_limit)
    {
        // The time limit of HiGHS applies to its run time, accumulated over
        // all the solves of the model.
        model_.setOptionValue("time_limit", model_.getRunTime() + time_limit);
    }

    bool infeasible() const { return model_.getModelStatus() == HighsModelStatus::kInfeasible; }

    bool optimal() const { return model_.getModelStatus() == HighsModelStatus::kOptimal; }

    Value objective() const { return model_.getObjectiveValue(); }
    Value dual(RowIdx row) const { return model_.getSolution().row_dual[row]; }
    Value primal(ColIdx col) const { return model_.getSolution().col_value[col]; }

private:

    Highs model_;

    /** Iteration limit beyond which an LP is solved again without presolve. */
    HighsInt simplex_iteration_limit_ = 100000;

};

#endif

#if CPLEX_FOUND

ILOSTLBEGIN

class LinearProgrammingSolverCplex: public LinearProgrammingSolver
{

public:

    LinearProgrammingSolverCplex(
            optimizationtools::ObjectiveDirection objective_sense,
            const std::vector<Value>& row_lower_bounds,
            const std::vector<Value>& row_upper_bounds):
        env_(),
        model_(env_),
        obj_(env_),
        ranges_(env_),
        cplex_(model_)
    {
        if (objective_sense == optimizationtools::ObjectiveDirection::Minimize) {
            obj_.setSense(IloObjective::Minimize);
        } else {
            obj_.setSense(IloObjective::Maximize);
        }
        model_.add(obj_);
        for (RowIdx i = 0; i < (RowIdx)row_lower_bounds.size(); ++i)
            ranges_.add(IloRange(
                        env_,
                        (row_lower_bounds[i] != -std::numeric_limits<Value>::infinity())? row_lower_bounds[i]: -IloInfinity,
                        (row_upper_bounds[i] !=  std::numeric_limits<Value>::infinity())? row_upper_bounds[i]: IloInfinity));
        model_.add(ranges_);
        cplex_.setOut(env_.getNullStream()); // Remove standard output
        cplex_.setParam(IloCplex::Param::Simplex::Tolerances::Optimality, 1e-9);
        //cplex_.setParam(IloCplex::Param::Threads, 1);
        //cplex_.setParam(IloCplex::Param::Preprocessing::Presolve, 0);
    }

    virtual ~LinearProgrammingSolverCplex()
    {
        env_.end();
    }

    void add_column(
            const std::vector<RowIdx>& row_indices,
            const std::vector<Value>& row_coefficients,
            Value objective_coefficient,
            Value lower_bound,
            Value upper_bound)
    {
        IloNumColumn col = obj_(objective_coefficient);
        for (RowIdx i = 0; i < (RowIdx)row_indices.size(); ++i)
            col += ranges_[row_indices[i]](row_coefficients[i]);
        vars_.push_back(IloNumVar(
                    col,
                    ((lower_bound != -std::numeric_limits<Value>::infinity())? lower_bound: -IloInfinity),
                    ((upper_bound != std::numeric_limits<Value>::infinity())? upper_bound: IloInfinity),
                    ILOFLOAT));
        model_.add(vars_.back());
    }

    void solve()
    {
        //std::cout << model_ << std::endl;
        cplex_.solve();
    }

    void set_time_limit(double time_limit)
    {
        if (std::isfinite(time_limit))
            cplex_.setParam(IloCplex::Param::TimeLimit, time_limit);
    }

    bool infeasible() const { return cplex_.getStatus() == IloAlgorithm::Infeasible; }

    bool optimal() const { return cplex_.getStatus() == IloAlgorithm::Optimal; }

    Value objective() const { return cplex_.getObjValue(); }
    Value dual(RowIdx row) const { return cplex_.getDual(ranges_[row]); }
    Value primal(ColIdx col) const { return cplex_.getValue(vars_[col]); }

private:

    IloEnv env_;
    IloModel model_;
    IloObjective obj_;
    IloRangeArray ranges_;
    std::vector<IloNumVar> vars_;
    IloCplex cplex_;

};

#endif

#if XPRESS_FOUND

class LinearProgrammingSolverXpress: public LinearProgrammingSolver
{

public:

    LinearProgrammingSolverXpress(
            optimizationtools::ObjectiveDirection objective_sense,
            const std::vector<Value>& row_lower_bounds,
            const std::vector<Value>& row_upper_bounds)
    {
        //std::cout << "LinearProgrammingSolverXpress::LinearProgrammingSolverXpress" << std::endl;
        XPRScreateprob(&problem_);
        XPRSsetintcontrol(problem_, XPRS_THREADS, 1);
        XPRSsetdblcontrol(problem_, XPRS_OPTIMALITYTOL, 1e-9);
        //XPRSsetlogfile(problem_, "xpress.log");
        // Objective.
        if (objective_sense == optimizationtools::ObjectiveDirection::Minimize) {
            XPRSchgobjsense(problem_, XPRS_OBJ_MINIMIZE);
        } else {
            XPRSchgobjsense(problem_, XPRS_OBJ_MAXIMIZE);
        }
        // Constraints.
        duals_ = std::vector<double>(row_lower_bounds.size(), 0.0);
        basis_rows_ = std::vector<int>(row_lower_bounds.size(), 0.0);
        ri_ = std::vector<int>(row_lower_bounds.size());
        std::vector<double> rhs(row_lower_bounds.size(), 0.0);
        std::vector<double> rng(row_lower_bounds.size(), 0.0);
        std::vector<char> row_types(row_lower_bounds.size());
        for (RowIdx row_id = 0;
                row_id < (RowIdx)row_lower_bounds.size();
                ++row_id) {
            if (row_upper_bounds[row_id] != +std::numeric_limits<Value>::infinity()) {
                rhs[row_id] = row_upper_bounds[row_id];
                if (row_lower_bounds[row_id] != -std::numeric_limits<Value>::infinity()) {
                    if (row_lower_bounds[row_id] == row_upper_bounds[row_id]) {
                        row_types[row_id] = 'E';
                    } else {
                        row_types[row_id] = 'R';
                        rng[row_id] = row_upper_bounds[row_id] - row_lower_bounds[row_id];
                    }
                } else {
                    row_types[row_id] = 'L';
                }
            } else if (row_lower_bounds[row_id] != -std::numeric_limits<Value>::infinity()) {
                rhs[row_id] = row_lower_bounds[row_id];
                row_types[row_id] = 'G';
            } else {
                rhs[row_id] = XPRS_PLUSINFINITY;
                row_types[row_id] = 'L';
            }
        }
        XPRSaddrows(
                problem_,
                row_lower_bounds.size(),
                0,
                row_types.data(),
                rhs.data(),
                rng.data(),
                NULL,
                NULL,
                NULL);
    }

    virtual ~LinearProgrammingSolverXpress()
    {
        XPRSdestroyprob(problem_);
    }

    void add_columns(
            const std::vector<std::vector<RowIdx>>& row_indices,
            const std::vector<std::vector<Value>>& row_coefficients,
            const std::vector<Value>& objective_coefficients,
            const std::vector<Value>& lower_bounds,
            const std::vector<Value>& upper_bounds)
    {
        std::vector<double> xprs_objective(objective_coefficients.size());
        std::vector<double> xprs_lower_bounds(lower_bounds.size());
        std::vector<double> xprs_upper_bounds(upper_bounds.size());
        std::vector<int> xprs_column_starts(row_indices.size() + 1);
        RowIdx number_of_elements = 0;
        for (const auto& e: row_coefficients)
            number_of_elements += e.size();
        std::vector<double> xprs_column_elements(number_of_elements);
        std::vector<int> xprs_row_indices(number_of_elements);

        RowIdx pos = 0;
        for (ColIdx col = 0; col < (ColIdx)row_indices.size(); ++col) {
            primals_.push_back(0.0);
            basis_cols_.push_back(0);
            xprs_objective[col] = objective_coefficients[col];
            xprs_lower_bounds[col] = ((lower_bounds[col] != -std::numeric_limits<Value>::infinity())? lower_bounds[col]: -XPRS_PLUSINFINITY);
            xprs_upper_bounds[col] = ((upper_bounds[col] != +std::numeric_limits<Value>::infinity())? upper_bounds[col]: +XPRS_PLUSINFINITY);
            xprs_column_starts[col] = pos;
            for (RowIdx row = 0; row < (RowIdx)row_indices[col].size(); ++row) {
                xprs_column_elements[pos] = row_coefficients[col][row];
                xprs_row_indices[pos] = row_indices[col][row];
                pos++;
            }
        }
        xprs_column_starts[row_indices.size()] = pos;

        XPRSaddcols(
                problem_,
                row_indices.size(),
                xprs_column_elements.size(),
                xprs_objective.data(),
                xprs_column_starts.data(),
                xprs_row_indices.data(),
                xprs_column_elements.data(),
                xprs_lower_bounds.data(),
                xprs_upper_bounds.data());
    }

    void solve()
    {
        //std::cout << "LinearProgrammingSolverXpress::solve" << std::endl;
        if (primals_.empty())
            return;
        if (has_basis_)
            XPRSloadbasis(problem_, basis_rows_.data(), basis_cols_.data());
        XPRSlpoptimize(problem_, "");
        XPRSgetlpsol(problem_, primals_.data(), NULL, duals_.data(), NULL);
        XPRSgetbasis(problem_, basis_rows_.data(), basis_cols_.data());
        XPRSgetintattrib(problem_, XPRS_LPSTATUS, &lp_status_);
        //XPRSwriteprob(problem_, "model.lp", "l");
        //XPRSwriteprob(problem_, "model.mps", "");
        has_basis_ = true;
    }

    void set_time_limit(double time_limit)
    {
        if (!std::isfinite(time_limit))
            return;
#ifdef XPRS_TIMELIMIT
        XPRSsetdblcontrol(problem_, XPRS_TIMELIMIT, time_limit);
#else
        // Whole seconds, 0 meaning no time limit.
        XPRSsetintcontrol(problem_, XPRS_MAXTIME, (std::max)(1, (int)std::ceil(time_limit)));
#endif
    }

    bool infeasible() const { return lp_status_ == XPRS_LP_INFEAS; }

    bool optimal() const { return lp_status_ == XPRS_LP_OPTIMAL; }

    Value objective() const
    {
        if (primals_.empty())
            return 0.0;
        double objective_value = 0.0;
        XPRSgetdblattrib(problem_, XPRS_LPOBJVAL, &objective_value);
        return objective_value;
    }

    Value dual(RowIdx row) const
    {
        return duals_[row];
    }

    Value primal(ColIdx col) const { return primals_[col]; }

private:

    XPRSprob problem_;
    bool has_basis_ = false;
    int lp_status_ = 0;
    std::vector<int> ri_;
    std::vector<int> basis_rows_;
    std::vector<int> basis_cols_;
    std::vector<double> primals_;
    std::vector<double> duals_;

};

#endif

#if KNITRO_FOUND

/**
 * Knitro backend.
 *
 * The model is set up and read back in batches to keep the number of calls
 * to the Knitro API to a minimum:
 * - the rows are added with a single 'KN_add_cons' call and their bounds set
 *   with one 'KN_set_con_lobnds_all' and one 'KN_set_con_upbnds_all' call;
 * - each batch of columns costs one 'KN_add_vars', 'KN_set_var_lobnds',
 *   'KN_set_var_upbnds', 'KN_add_obj_linear_struct' and
 *   'KN_add_con_linear_struct' call, whatever its size;
 * - after each 'KN_solve', the status, objective, primal values and duals are
 *   all retrieved by a single 'KN_get_solution' call and cached, so that
 *   'objective()', 'primal()' and 'dual()' don't call Knitro at all.
 */
class LinearProgrammingSolverKnitro: public LinearProgrammingSolver
{

public:

    LinearProgrammingSolverKnitro(
            optimizationtools::ObjectiveDirection objective_sense,
            const std::vector<Value>& row_lower_bounds,
            const std::vector<Value>& row_upper_bounds):
        number_of_rows_(row_lower_bounds.size())
    {
        check(KN_new(&kc_), "KN_new");
        check(KN_set_int_param(kc_, KN_PARAM_OUTLEV, KN_OUTLEV_NONE), "KN_set_int_param(outlev)");
        // A vertex solution is needed (the primal values are used for
        // rounding/diving), and the primal simplex is the natural choice to
        // re-optimize after adding columns.
        check(KN_set_int_param(kc_, KN_PARAM_LP_ALGORITHM, KN_LP_ALG_PRIMALSIMPLEX), "KN_set_int_param(lp_algorithm)");
        check(KN_set_int_param(kc_, KN_PARAM_NUMTHREADS, 1), "KN_set_int_param(numthreads)");
        check(KN_set_double_param(kc_, KN_PARAM_OPTTOL, 1e-9), "KN_set_double_param(opttol)");
        check(KN_set_obj_goal(
                    kc_,
                    (objective_sense == optimizationtools::ObjectiveDirection::Minimize)?
                    KN_OBJGOAL_MINIMIZE:
                    KN_OBJGOAL_MAXIMIZE),
                "KN_set_obj_goal");

        if (number_of_rows_ == 0)
            return;
        check(KN_add_cons(kc_, number_of_rows_, NULL), "KN_add_cons");
        std::vector<double> kn_lower_bounds(number_of_rows_);
        std::vector<double> kn_upper_bounds(number_of_rows_);
        for (RowIdx row_id = 0; row_id < number_of_rows_; ++row_id) {
            kn_lower_bounds[row_id] = to_knitro(row_lower_bounds[row_id]);
            kn_upper_bounds[row_id] = to_knitro(row_upper_bounds[row_id]);
        }
        check(KN_set_con_lobnds_all(kc_, kn_lower_bounds.data()), "KN_set_con_lobnds_all");
        check(KN_set_con_upbnds_all(kc_, kn_upper_bounds.data()), "KN_set_con_upbnds_all");
    }

    virtual ~LinearProgrammingSolverKnitro()
    {
        KN_free(&kc_);
    }

    void add_columns(
            const std::vector<std::vector<RowIdx>>& row_indices,
            const std::vector<std::vector<Value>>& row_coefficients,
            const std::vector<Value>& objective_coefficients,
            const std::vector<Value>& lower_bounds,
            const std::vector<Value>& upper_bounds)
    {
        KNINT number_of_new_columns = row_indices.size();
        if (number_of_new_columns == 0)
            return;

        std::vector<KNINT> kn_column_indices(number_of_new_columns);
        check(KN_add_vars(kc_, number_of_new_columns, kn_column_indices.data()), "KN_add_vars");

        std::vector<double> kn_lower_bounds(number_of_new_columns);
        std::vector<double> kn_upper_bounds(number_of_new_columns);
        KNLONG number_of_elements = 0;
        for (ColIdx col = 0; col < number_of_new_columns; ++col) {
            kn_lower_bounds[col] = to_knitro(lower_bounds[col]);
            kn_upper_bounds[col] = to_knitro(upper_bounds[col]);
            number_of_elements += row_indices[col].size();
        }
        std::vector<KNINT> kn_element_rows(number_of_elements);
        std::vector<KNINT> kn_element_columns(number_of_elements);
        std::vector<double> kn_element_values(number_of_elements);
        KNLONG pos = 0;
        for (ColIdx col = 0; col < number_of_new_columns; ++col) {
            for (RowIdx row = 0; row < (RowIdx)row_indices[col].size(); ++row) {
                kn_element_rows[pos] = row_indices[col][row];
                kn_element_columns[pos] = kn_column_indices[col];
                kn_element_values[pos] = row_coefficients[col][row];
                pos++;
            }
        }

        check(KN_set_var_lobnds(
                    kc_,
                    number_of_new_columns,
                    kn_column_indices.data(),
                    kn_lower_bounds.data()),
                "KN_set_var_lobnds");
        check(KN_set_var_upbnds(
                    kc_,
                    number_of_new_columns,
                    kn_column_indices.data(),
                    kn_upper_bounds.data()),
                "KN_set_var_upbnds");
        check(KN_add_obj_linear_struct(
                    kc_,
                    number_of_new_columns,
                    kn_column_indices.data(),
                    objective_coefficients.data()),
                "KN_add_obj_linear_struct");
        if (number_of_elements > 0) {
            check(KN_add_con_linear_struct(
                        kc_,
                        number_of_elements,
                        kn_element_rows.data(),
                        kn_element_columns.data(),
                        kn_element_values.data()),
                    "KN_add_con_linear_struct");
        }

        number_of_columns_ += number_of_new_columns;
    }

    void solve()
    {
        if (number_of_columns_ == 0)
            return;
        status_ = KN_solve(kc_);
        // Negative codes below -500 are errors (license, memory, bad
        // input...): the solution would be meaningless.
        if (status_ <= -500) {
            throw std::runtime_error(
                    "columngenerationsolver::LinearProgrammingSolverKnitro::solve: "
                    "KN_solve returned " + std::to_string(status_) + ".");
        }
        // 'KN_get_solution' fills 'lambda' with the multipliers of the
        // constraints followed by those of the variables.
        primals_.resize(number_of_columns_);
        lambdas_.resize(number_of_rows_ + number_of_columns_);
        int status = 0;
        check(KN_get_solution(
                    kc_,
                    &status,
                    &objective_,
                    primals_.data(),
                    lambdas_.data()),
                "KN_get_solution");
    }

    void set_time_limit(double time_limit)
    {
        if (std::isfinite(time_limit)) {
            check(KN_set_double_param(kc_, KN_PARAM_MAXTIMEREAL, time_limit),
                    "KN_set_double_param(maxtimereal)");
        }
    }

    bool infeasible() const
    {
        // Same classification as mathoptsolverscmake::is_infeasible.
        if (status_ <= KN_RC_INFEASIBLE && status_ > KN_RC_UNBOUNDED)
            return true;
        if (status_ == KN_RC_UNBOUNDED_OR_INFEAS)
            return true;
        if (status_ <= KN_RC_ITER_LIMIT_INFEAS && status_ >= KN_RC_MIP_NODE_LIMIT_INFEAS)
            return true;
        return false;
    }

    bool optimal() const { return status_ == KN_RC_OPTIMAL_OR_SATISFACTORY; }

    Value objective() const { return objective_; }

    /**
     * Knitro's Lagrangian is 'f(x) + sum_i lambda_i c_i(x)', so its
     * multipliers are the opposite of the usual LP duals.
     */
    Value dual(RowIdx row) const { return (row < (RowIdx)lambdas_.size())? -lambdas_[row]: 0.0; }

    Value primal(ColIdx col) const { return (col < (ColIdx)primals_.size())? primals_[col]: 0.0; }

private:

    static double to_knitro(Value value)
    {
        if (value == -std::numeric_limits<Value>::infinity())
            return -KN_INFINITY;
        if (value == +std::numeric_limits<Value>::infinity())
            return KN_INFINITY;
        return value;
    }

    static void check(int return_code, const std::string& function_name)
    {
        if (return_code != 0) {
            throw std::runtime_error(
                    "columngenerationsolver::LinearProgrammingSolverKnitro: "
                    + function_name + " returned "
                    + std::to_string(return_code) + ".");
        }
    }

    KN_context* kc_ = nullptr;

    RowIdx number_of_rows_ = 0;

    ColIdx number_of_columns_ = 0;

    int status_ = 0;

    double objective_ = 0.0;

    std::vector<double> primals_;

    std::vector<double> lambdas_;

};

#endif

inline std::unique_ptr<LinearProgrammingSolver> make_linear_programming_solver(
        SolverName solver_name,
        optimizationtools::ObjectiveDirection objective_sense,
        const std::vector<Value>& row_lower_bounds,
        const std::vector<Value>& row_upper_bounds)
{
    std::unique_ptr<LinearProgrammingSolver> solver = NULL;
#if CPLEX_FOUND
    if (solver_name == SolverName::CPLEX)
        solver = std::unique_ptr<LinearProgrammingSolver>(
                new LinearProgrammingSolverCplex(
                    objective_sense,
                    row_lower_bounds,
                    row_upper_bounds));
#endif
#if CLP_FOUND
    if (solver_name == SolverName::CLP) {
        solver = std::unique_ptr<LinearProgrammingSolver>(
                new LinearProgrammingSolverClp(
                    objective_sense,
                    row_lower_bounds,
                    row_upper_bounds));
    }
#endif
#if HIGHS_FOUND
    if (solver_name == SolverName::Highs) {
        solver = std::unique_ptr<LinearProgrammingSolver>(
                new LinearProgrammingSolverHighs(
                    objective_sense,
                    row_lower_bounds,
                    row_upper_bounds));
    }
#endif
#if XPRESS_FOUND
    if (solver_name == SolverName::Xpress) {
        solver = std::unique_ptr<LinearProgrammingSolver>(
                new LinearProgrammingSolverXpress(
                    objective_sense,
                    row_lower_bounds,
                    row_upper_bounds));
    }
#endif
#if KNITRO_FOUND
    if (solver_name == SolverName::Knitro) {
        solver = std::unique_ptr<LinearProgrammingSolver>(
                new LinearProgrammingSolverKnitro(
                    objective_sense,
                    row_lower_bounds,
                    row_upper_bounds));
    }
#endif
    if (solver == NULL) {
        throw std::runtime_error("ERROR, no linear programming solver found");
    }
    return solver;
}

}
