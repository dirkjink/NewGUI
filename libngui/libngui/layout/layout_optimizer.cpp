/*
 * Copyright 2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/LayoutOptimizer.cpp (commit
 * b1d497bb69). NewGUI: the active set method is Haiku's, the solution of its
 * subproblems is not. Haiku treats the constraints as any matrix (QR
 * decomposition, elimination of dependent rows, dense products), which costs
 * the cube of the variables in every iteration: a grid of 512 columns with
 * spans did not finish within a minute. Here the solver uses that every
 * constraint bounds the difference of two variables. add_constraints_from()
 * copies the constraints of the other optimizer: Haiku counted its own (none,
 * when it is called on a fresh clone) and so copied nothing. The active-set
 * loop gives up after a number of iterations that grows with the constraints;
 * Haiku's ran until it found the optimum.
 */

#include <libngui/layout/private/layout_optimizer.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ngui::layout::details {

// \class LayoutOptimizer
//
// Given a set of layout constraints, a feasible solution, and a desired
// (non-)solution this class finds an optimal solution. The optimization
// criterion is to minimize the norm of the difference to the desired
// (non-)solution.
//
// It does so by implementing an active set method algorithm. The basic idea is
// to start with the subset of the constraints that are barely satisfied by the
// feasible solution, i.e. including all equality constraints and those
// inequality constraints that are still satisfied, if restricted to equality
// constraints. This set is called active set, the contained constraints active
// constraints.
//
// Considering all of the active constraints equality constraints a new solution
// is computed, which still satisfies all those equality constraints and is
// optimal with respect to the optimization criterion.
//
// If the new solution equals the previous one, we find the inequality
// constraint that, by keeping it in the active set, prevents us most from
// further optimizing the solution. If none really does, we're done, having
// found the globally optimal solution. Otherwise we remove the found constraint
// from the active set and try again.
//
// If the new solution does not equal the previous one, it might violate one or
// more of the inactive constraints. If that is the case, we add the
// most-violated constraint to the active set and adjust the new solution such
// that barely satisfies that constraint. Otherwise, we don't adjust the
// computed solution. With the adjusted respectively unadjusted solution we
// enter the next iteration, i.e. by computing a new optimal solution with
// respect to the active set.
//
// The variables of the solver are the sums x_i of the sizes up to element i,
// so each constraint bounds a difference x_right - x_left, where left = -1
// stands for 0. The active constraints, taken as equalities, therefore join
// the variables to groups: a step moves all variables of a group by the same
// amount, and the group of the 0 not at all. That leaves one unknown per other
// group. The matrix of the criterion couples neighboring variables only, so
// the system for these unknowns is that of a graph whose edges are the
// neighbors in different groups. It is symmetric, positive definite and, for
// constraints that span few elements, a narrow band. The constraints that join
// two groups form a forest, on which the multipliers follow from the leaves
// inwards.

namespace {

// 0, 1, ... \a count - 1.
std::vector<std::size_t> own_indices(std::size_t count) {
  std::vector<std::size_t> indices(count);
  for (std::size_t i = 0; i < count; i++) {
    indices[i] = i;
  }
  return indices;
}

// y = Gx + d, the gradient of the criterion, where G has the form:
//  2 -1  0     ...   0  0
// -1  2 -1  0  ...   .  .
//  0 -1  2           .  .
//  .  0     .        .  .
//  .           .     0  0
//  .              . -1  0
//  0    ...    0 -1  2 -1
//  0    ...         -1  1
std::vector<double> gradient_of(std::span<const double> x,
                                std::span<const double> d) {
  std::vector<double> y(d.begin(), d.end());
  for (std::size_t i = 0; i < x.size(); i++) {
    const double step = x[i] - (i > 0 ? x[i - 1] : 0);
    y[i] += step;
    if (i > 0) {
      y[i - 1] -= step;
    }
  }
  return y;
}

// A symmetric positive definite matrix: of each row the entries from the
// first that is not zero to the diagonal. The Cholesky decomposition fills no
// entry before them.
class EnvelopeMatrix {
 public:
  // \a first holds for each row the column of its first entry.
  explicit EnvelopeMatrix(std::vector<std::size_t> first)
      : first_(std::move(first)), start_(first_.size() + 1) {
    for (std::size_t row = 0; row < first_.size(); row++) {
      start_[row + 1] = start_[row] + (row - first_[row] + 1);
    }
    values_.resize(start_.back());
  }

  // The entry at \a row and \a column, from the row's first to its diagonal.
  double& at(std::size_t row, std::size_t column) {
    return values_[start_[row] + (column - first_[row])];
  }

  // Replaces \a b by the solution of this matrix times it; the matrix holds
  // its decomposition afterwards. false if it is not positive definite, or
  // holds a value that is not a number.
  [[nodiscard]] bool solve(std::span<double> b) {
    const std::size_t size = first_.size();
    for (std::size_t row = 0; row < size; row++) {
      for (std::size_t column = first_[row]; column < row; column++) {
        at(row, column) =
            (at(row, column) - row_product(row, column)) / at(column, column);
      }
      const double square = at(row, row) - row_product(row, row);
      if (!(square > 0)) {
        return false;
      }
      at(row, row) = std::sqrt(square);
      for (std::size_t column = first_[row]; column < row; column++) {
        b[row] -= at(row, column) * b[column];
      }
      b[row] /= at(row, row);
    }
    for (std::size_t row = size; row-- > 0;) {
      b[row] /= at(row, row);
      for (std::size_t column = first_[row]; column < row; column++) {
        b[column] -= at(row, column) * b[row];
      }
    }
    return true;
  }

 private:
  // The product of the rows \a row and \a column up to column \a column.
  [[nodiscard]] double row_product(std::size_t row, std::size_t column) const {
    const std::size_t from = std::max(first_[row], first_[column]);
    const std::span<const double> values = values_;
    const auto left =
        values.subspan(start_[row] + (from - first_[row]), column - from);
    const auto right =
        values.subspan(start_[column] + (from - first_[column]), column - from);
    return std::inner_product(left.begin(), left.end(), right.begin(), 0.0);
  }

  std::vector<std::size_t> first_;
  std::vector<std::size_t> start_;
  std::vector<double> values_;
};

// The active-set loop gives up after this many iterations per constraint
// and variable, and not before this many in all.
constexpr std::int64_t solver_iterations_per_constraint = 8;
constexpr std::int64_t min_solver_iterations = 64;

}  // namespace

struct LayoutOptimizer::Constraint {
  Constraint(std::int32_t left_sum, std::int32_t right_sum, double bound,
             bool is_equality)
      : left(left_sum), right(right_sum), value(bound), equality(is_equality) {}

  [[nodiscard]] double actual_value(std::span<const double> values) const {
    double result = 0;
    if (right >= 0) {
      result = values[static_cast<std::size_t>(right)];
    }
    if (left >= 0) {
      result -= values[static_cast<std::size_t>(left)];
    }
    return result;
  }

  // The nodes of the graph: 0 for the constant 0, i + 1 for variable i.
  [[nodiscard]] std::size_t left_node() const {
    return left < 0 ? 0 : static_cast<std::size_t>(left) + 1;
  }
  [[nodiscard]] std::size_t right_node() const {
    return right < 0 ? 0 : static_cast<std::size_t>(right) + 1;
  }

  std::int32_t left;
  std::int32_t right;
  double value;
  bool equality;
  // whether it is in the active set, during a solve
  bool active{false};
};

struct LayoutOptimizer::Groups {
  // stands for the group of the constant 0, which does not move
  static constexpr std::size_t fixed = std::numeric_limits<std::size_t>::max();

  // The step from a point with the gradient \a gradient to the optimum of the
  // subproblem, for each variable; std::nullopt if it has no solution.
  [[nodiscard]] std::optional<std::vector<double>> step(
      std::span<const double> gradient) const;

  // for each node its group
  std::vector<std::size_t> group;
  // the number of groups apart from the fixed one
  std::size_t count{0};
  // for each active constraint whether it joined two groups; the others say
  // nothing that those before them do not
  std::vector<bool> independent;
};

LayoutOptimizer::LayoutOptimizer(std::int32_t variable_count)
    : variable_count_(variable_count) {}

LayoutOptimizer::~LayoutOptimizer() = default;

// Adds a constraint of the form
//   \sum_{i=left+1}^{right} x_i >=/= value, if left < right
//   -\sum_{i=right+1}^{left} x_i >=/= value, if left > right
// If \a equality is \c true, the constraint is an equality constraint.
void LayoutOptimizer::add_constraint(std::int32_t left, std::int32_t right,
                                     double value, bool equality) {
  constraints_.push_back(
      std::make_unique<Constraint>(left, right, value, equality));
}

bool LayoutOptimizer::add_constraints_from(const LayoutOptimizer* other) {
  if ((other == nullptr) || other->variable_count_ != variable_count_) {
    return false;
  }

  for (const std::unique_ptr<Constraint>& constraint : other->constraints_) {
    add_constraint(constraint->left, constraint->right, constraint->value,
                   constraint->equality);
  }

  return true;
}

void LayoutOptimizer::remove_all_constraints() { constraints_.clear(); }

// Solves the quadratic program (QP) given by the constraints added via
// add_constraint(), the additional constraint \sum_{i=0}^{n-1} x_i = size,
// and the optimization criterion to minimize
// \sum_{i=0}^{n-1} (x_i - desired[i])^2.
// The \a values array must contain a feasible solution when called and will
// be overwritten with the optimal solution the method computes.
bool LayoutOptimizer::solve(const double* desired, double size,
                            double* values) {
  if (variable_count_ == 0 || desired == nullptr || values == nullptr) {
    return false;
  }

  // add sum constraint
  add_constraint(-1, variable_count_ - 1, size, true);

  const auto count = static_cast<std::size_t>(variable_count_);
  const bool success =
      solve_active_set(std::span(desired, count), std::span(values, count));

  // remove sum constraint
  constraints_.pop_back();

  return success;
}

bool LayoutOptimizer::solve_active_set(std::span<const double> desired,
                                       std::span<double> values) {
  // our QP is supposed to be in this form:
  //   min_x 1/2x^TGx + x^Td
  //   s.t. a_i^Tx = b_i,  i \in E
  //        a_i^Tx >= b_i, i \in I

  // init our initial x
  std::vector<double> x(values.size());
  std::partial_sum(values.begin(), values.end(), x.begin());

  // init d
  // Note that the values of d and of G result from rewriting the
  // ||x - desired|| we actually want to minimize.
  std::vector<double> d(desired.size());
  for (std::size_t i = 0; i < d.size(); i++) {
    d[i] = (i + 1 < d.size() ? desired[i + 1] : 0) - desired[i];
  }

  // init active set
  std::vector<Constraint*> active_constraints;
  active_constraints.reserve(constraints_.size());
  for (const std::unique_ptr<Constraint>& constraint : constraints_) {
    constraint->active =
        fuzzy_equals(constraint->actual_value(x), constraint->value);
    if (constraint->active) {
      active_constraints.push_back(constraint.get());
    }
  }

  // The main loop: Each iteration we try to get closer to the optimum
  // solution. We compute a vector p that brings our x closer to the optimum.
  // We do that by computing the QP resulting from our active constraint set,
  // W^k. Afterward each iteration we adjust the active set.
  // NewGUI: the iterations are limited. Each one adds a constraint to the
  // active set, drops one or takes the last step, so a solve that converges
  // needs a few per constraint (the tests and the fuzz corpus stay below
  // one per constraint). Without a limit the loop ends only at the optimum
  // or at a system it cannot solve: values that never compare equal (NaN),
  // or a constraint that the fuzzy comparisons drop and add in turn, would
  // keep it running, and the window thread with it. Giving up is a failed
  // solve, for which the caller has the weighted distribution.
  const std::int64_t max_iterations = std::max<std::int64_t>(
      min_solver_iterations,
      solver_iterations_per_constraint *
          (static_cast<std::int64_t>(constraints_.size()) + variable_count_));
  for (std::int64_t iteration = 0; iteration < max_iterations; iteration++) {
    // solve the QP:
    //   min_p 1/2p^TGp + g_k^Tp
    //   s.t. a_i^Tp = 0
    //   with a_i \in active_constraints
    //        g_k = Gx_k + d
    //        p = x - x_k
    const Groups groups = group_variables(active_constraints);
    const std::optional<std::vector<double>> p = groups.step(gradient_of(x, d));
    if (!p) {
      return false;
    }
    // NewGUI: a whole step ends at the optimum of the subproblem; Haiku
    // computed the next one to find that it is zero.
    if (!step_towards_optimum(active_constraints, *p, x)) {
      continue;
    }

    // compute Lagrange multipliers lambda_i
    // if lambda_i >= 0 for all i \in W^k \intersect inequality constraints
    // (the active inequality constraints), then we're done.
    // Otherwise remove the constraint with the smallest lambda_i
    // from the active set.
    const ActiveSetStep result = drop_negative_multiplier(
        active_constraints, groups.independent, gradient_of(x, d));
    if (result == ActiveSetStep::solved) {
      std::adjacent_difference(x.begin(), x.end(), values.begin());
      return true;
    }
    if (result == ActiveSetStep::failed) {
      return false;
    }
  }

  // no optimum within the limit
  return false;
}

// Joins the variables of each active constraint, and numbers the groups by
// their first variable.
LayoutOptimizer::Groups LayoutOptimizer::group_variables(
    std::span<Constraint* const> active_constraints) const {
  const std::size_t nodes = static_cast<std::size_t>(variable_count_) + 1;
  // each node's parent in its group's tree; the root is the smallest node
  std::vector<std::size_t> parents = own_indices(nodes);
  const auto root_of = [&parents](std::size_t node) {
    while (parents[node] != node) {
      parents[node] = parents[parents[node]];
      node = parents[node];
    }
    return node;
  };

  Groups groups;
  groups.independent.reserve(active_constraints.size());
  for (const Constraint* constraint : active_constraints) {
    const std::size_t left = root_of(constraint->left_node());
    const std::size_t right = root_of(constraint->right_node());
    groups.independent.push_back(left != right);
    parents[std::max(left, right)] = std::min(left, right);
  }

  groups.group.assign(nodes, Groups::fixed);
  for (std::size_t node = 1; node < nodes; node++) {
    const std::size_t root = root_of(node);
    groups.group[node] = root == node ? groups.count++ : groups.group[root];
  }
  return groups;
}

std::optional<std::vector<double>> LayoutOptimizer::Groups::step(
    std::span<const double> gradient) const {
  // Neighboring variables of different groups couple these. The first
  // variable is coupled to the constant 0; nothing follows the last one.
  std::vector<std::size_t> first = own_indices(count);
  const auto for_each_coupling = [this](const auto& function) {
    for (std::size_t node = 1; node < group.size(); node++) {
      const auto [before, after] = std::minmax(group[node - 1], group[node]);
      if (before != after) {
        function(before, after);
      }
    }
  };
  for_each_coupling([&first](std::size_t before, std::size_t after) {
    if (after != fixed) {
      first[after] = std::min(first[after], before);
    }
  });

  EnvelopeMatrix matrix(std::move(first));
  for_each_coupling([&matrix](std::size_t before, std::size_t after) {
    matrix.at(before, before) += 1;
    if (after != fixed) {
      matrix.at(after, after) += 1;
      matrix.at(after, before) -= 1;
    }
  });
  std::vector<double> steps(count);
  for (std::size_t i = 0; i < gradient.size(); i++) {
    if (group[i + 1] != fixed) {
      steps[group[i + 1]] -= gradient[i];
    }
  }
  if (!matrix.solve(steps)) {
    return std::nullopt;
  }

  std::vector<double> p(gradient.size());
  for (std::size_t i = 0; i < p.size(); i++) {
    p[i] = group[i + 1] != fixed ? steps[group[i + 1]] : 0;
  }
  return p;
}

// Computes the Lagrange multipliers of the active constraints and removes the
// inequality constraint with the smallest negative one from the active set.
// Reports solved when there is none.
LayoutOptimizer::ActiveSetStep LayoutOptimizer::drop_negative_multiplier(
    std::vector<Constraint*>& active_constraints,
    const std::vector<bool>& independent, std::span<const double> gradient) {
  // The derivation of the Lagrangian yields:
  //   \sum_{i \in W^k}(lambda_ia_i) = Gx_k + d
  // which says for each variable what the multipliers of its constraints sum
  // up to. A variable with one constraint gives that one's multiplier; taking
  // it off leaves another such variable, as the constraints form a forest.
  std::vector<double> rest(gradient.size() + 1);
  std::ranges::copy(gradient, rest.begin() + 1);
  // for each node the number of its constraints left and the exclusive or of
  // their indices, which is the index of the last one
  std::vector<std::size_t> degrees(rest.size());
  std::vector<std::size_t> incident(rest.size());
  for (std::size_t i = 0; i < active_constraints.size(); i++) {
    if (independent[i]) {
      for (const std::size_t node : {active_constraints[i]->left_node(),
                                     active_constraints[i]->right_node()}) {
        degrees[node]++;
        incident[node] ^= i;
      }
    }
  }

  double min_lambda = 0;
  std::size_t min_index = active_constraints.size();
  for (std::size_t start = 1; start < rest.size(); start++) {
    // the constant 0 has no equation, so it is never a leaf
    for (std::size_t node = start; node != 0 && degrees[node] == 1;) {
      const std::size_t index = incident[node];
      const Constraint& constraint = *active_constraints[index];
      const bool is_right = constraint.right_node() == node;
      const std::size_t other =
          is_right ? constraint.left_node() : constraint.right_node();
      const double lambda = is_right ? rest[node] : -rest[node];
      rest[other] += rest[node];
      degrees[node] = 0;
      degrees[other]--;
      incident[other] ^= index;
      if (!constraint.equality && lambda < min_lambda) {
        min_lambda = lambda;
        min_index = index;
      }
      node = other;
    }
  }
  if (std::isnan(std::accumulate(rest.begin(), rest.end(), 0.0))) {
    return ActiveSetStep::failed;
  }

  // if the min lambda is >= 0, we're done
  if (min_index == active_constraints.size() || fuzzy_equals(min_lambda, 0)) {
    return ActiveSetStep::solved;
  }

  // remove it from the active set
  active_constraints[min_index]->active = false;
  active_constraints.erase(active_constraints.begin() +
                           static_cast<std::ptrdiff_t>(min_index));
  return ActiveSetStep::proceed;
}

// Moves x along p as far as the inactive constraints allow; the constraint
// that stops it short of the full step joins the active set.
bool LayoutOptimizer::step_towards_optimum(
    std::vector<Constraint*>& active_constraints, std::span<const double> p,
    std::span<double> x) const {
  // compute alpha_k
  double alpha = 1;
  Constraint* barrier = nullptr;
  // if alpha_k < 1, add a barrier constraint to W^k
  for (const std::unique_ptr<Constraint>& constraint : constraints_) {
    if (constraint->active) {
      continue;
    }

    const double divider = constraint->actual_value(p);
    if (divider > 0 || fuzzy_equals(divider, 0)) {
      continue;
    }

    // (b_i - a_i^Tx_k) / a_i^Tp_k
    const double alpha_i =
        (constraint->value - constraint->actual_value(x)) / divider;
    if (alpha_i < alpha) {
      alpha = alpha_i;
      barrier = constraint.get();
    }
  }

  if (barrier != nullptr) {
    barrier->active = true;
    active_constraints.push_back(barrier);
  }

  // x += p * alpha;
  for (std::size_t i = 0; i < x.size(); i++) {
    x[i] += p[i] * alpha;
  }
  return barrier == nullptr;
}

}  // namespace ngui::layout::details
