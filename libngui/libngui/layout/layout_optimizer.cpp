/*
 * Copyright 2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/LayoutOptimizer.cpp (commit
 * b1d497bb69). The algorithm is Haiku's, statement by statement. NewGUI: the
 * variable-length arrays became std::vector, the matrices Matrix, BList a
 * std::vector; the tracing is gone; the longest functions are split into
 * helpers. add_constraints_from() copies the constraints of the other
 * optimizer: Haiku counted its own (none, when it is called on a fresh
 * clone) and so copied nothing. add_constraint() returns nothing: Haiku's
 * could fail to allocate, here that throws. The active-set loop gives up
 * after a number of iterations that grows with the constraints; Haiku's ran
 * until it found the optimum.
 */

#include <libngui/layout/private/layout_optimizer.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace ngui::layout::details {

// Haiku's solver, statement by statement: its matrices are arrays of row
// pointers (Matrix) and its vectors pointers with a length, indexed as in
// Haiku.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)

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

Matrix::Matrix(int m, int n)
    : values_(static_cast<std::size_t>(m) * static_cast<std::size_t>(n)),
      rows_(static_cast<std::size_t>(m)) {
  double* row = values_.data();
  for (int i = 0; i < m; i++, row += n) {
    rows_[static_cast<std::size_t>(i)] = row;
  }
}

Matrix::operator double**() { return rows_.data(); }

namespace {

inline bool is_zero(double* x, int n) {
  for (int i = 0; i < n; i++) {
    if (!fuzzy_equals(x[i], 0)) {
      return false;
    }
  }

  return true;
}

inline void add_vectors(double* x, const double* y, int n) {
  for (int i = 0; i < n; i++) {
    x[i] += y[i];
  }
}

inline void add_vectors_scaled(double* x, const double* y, double scalar,
                               int n) {
  for (int i = 0; i < n; i++) {
    x[i] += y[i] * scalar;
  }
}

inline void negate_vector(double* x, int n) {
  for (int i = 0; i < n; i++) {
    x[i] = -x[i];
  }
}

// y = Ax A: m x n matrix
inline void multiply_matrix_vector(const double* const* a, const double* x,
                                   int m, int n, double* y) {
  for (int i = 0; i < m; i++) {
    double sum = 0;
    for (int k = 0; k < n; k++) {
      sum += a[i][k] * x[k];
    }
    y[i] = sum;
  }
}

// c = a*b
void multiply_matrices(const double* const* a, const double* const* b,
                       double** c, int m, int n, int l) {
  for (int i = 0; i < m; i++) {
    for (int j = 0; j < l; j++) {
      double sum = 0;
      for (int k = 0; k < n; k++) {
        sum += a[i][k] * b[k][j];
      }
      c[i][j] = sum;
    }
  }
}

inline void transpose_matrix(const double* const* a, double** atrans, int m,
                             int n) {
  for (int i = 0; i < m; i++) {
    for (int k = 0; k < n; k++) {
      atrans[k][i] = a[i][k];
    }
  }
}

inline void zero_matrix(double** a, int m, int n) {
  for (int i = 0; i < m; i++) {
    for (int k = 0; k < n; k++) {
      a[i][k] = 0;
    }
  }
}

inline void copy_matrix(const double* const* a, double** b, int m, int n) {
  for (int i = 0; i < m; i++) {
    for (int k = 0; k < n; k++) {
      b[i][k] = a[i][k];
    }
  }
}

inline void multiply_optimization_matrix_vector(const double* x, int n,
                                                double* y) {
  // The matrix has the form:
  //  2 -1  0     ...   0  0
  // -1  2 -1  0  ...   .  .
  //  0 -1  2           .  .
  //  .  0     .        .  .
  //  .           .     0  0
  //  .              . -1  0
  //  0    ...    0 -1  2 -1
  //  0    ...         -1  1
  if (n == 1) {
    y[0] = x[0];
    return;
  }

  y[0] = 2 * x[0] - x[1];
  for (int i = 1; i < n - 1; i++) {
    y[i] = 2 * x[i] - x[i - 1] - x[i + 1];
  }
  y[n - 1] = x[n - 1] - x[n - 2];
}

inline void multiply_optimization_matrix_matrix(const double* const* a, int m,
                                                int n, double** b) {
  if (m == 1) {
    std::memcpy(b[0], a[0], static_cast<std::size_t>(n) * sizeof(double));
    return;
  }

  for (int k = 0; k < n; k++) {
    b[0][k] = 2 * a[0][k] - a[1][k];
    for (int i = 1; i < m - 1; i++) {
      b[i][k] = 2 * a[i][k] - a[i - 1][k] - a[i + 1][k];
    }
    b[m - 1][k] = a[m - 1][k] - a[m - 2][k];
  }
}

bool solve_equations(double** a, int n, double* b) {
  // index array for row permutation
  // Note: We could eliminate it, if we would permutate the row pointers of a.
  std::vector<int> indices(static_cast<std::size_t>(n));
  for (int i = 0; i < n; i++) {
    indices[static_cast<std::size_t>(i)] = i;
  }

  // forward elimination
  for (int i = 0; i < n - 1; i++) {
    // find pivot
    int pivot = i;
    double pivot_value = std::fabs(a[indices[static_cast<std::size_t>(i)]][i]);
    for (int j = i + 1; j < n; j++) {
      const int index = indices[static_cast<std::size_t>(j)];
      const double value = std::fabs(a[index][i]);
      if (value > pivot_value) {
        pivot = j;
        pivot_value = value;
      }
    }

    if (fuzzy_equals(pivot_value, 0)) {
      // the matrix is not regular
      return false;
    }

    if (pivot != i) {
      std::swap(indices[static_cast<std::size_t>(i)],
                indices[static_cast<std::size_t>(pivot)]);
      std::swap(b[i], b[pivot]);
    }
    pivot = indices[static_cast<std::size_t>(i)];

    // eliminate
    for (int j = i + 1; j < n; j++) {
      const int index = indices[static_cast<std::size_t>(j)];
      const double q = -a[index][i] / a[pivot][i];
      a[index][i] = 0;
      for (int k = i + 1; k < n; k++) {
        a[index][k] += a[pivot][k] * q;
      }
      b[j] += b[i] * q;
    }
  }

  // backwards substitution
  for (int i = n - 1; i >= 0; i--) {
    const int index = indices[static_cast<std::size_t>(i)];
    double sum = b[i];
    for (int j = i + 1; j < n; j++) {
      sum -= a[index][j] * b[j];
    }

    b[i] = sum / a[index][i];
  }

  return true;
}

// Finds the pivot row for row i: the row with the largest absolute value in
// the column. Advances the column past columns that are zero from row i on.
int find_dependency_pivot(double** a, const std::vector<int>& indices, int i,
                          int m, int n, int& column) {
  int pivot = i;
  while (column < n) {
    double pivot_value =
        std::fabs(a[indices[static_cast<std::size_t>(i)]][column]);
    for (int j = i + 1; j < m; j++) {
      const int index = indices[static_cast<std::size_t>(j)];
      const double value = std::fabs(a[index][column]);
      if (value > pivot_value) {
        pivot = j;
        pivot_value = value;
      }
    }

    if (!fuzzy_equals(pivot_value, 0)) {
      break;
    }

    column++;
  }

  return pivot;
}

int compute_dependencies(double** a, int m, int n,
                         std::vector<bool>& independent) {
  // index array for row permutation
  // Note: We could eliminate it, if we would permutate the row pointers of a.
  std::vector<int> indices(static_cast<std::size_t>(m));
  for (int i = 0; i < m; i++) {
    indices[static_cast<std::size_t>(i)] = i;
  }

  // forward elimination
  const int iterations = (m > n ? n : m);
  int i = 0;
  int column = 0;
  for (; i < iterations && column < n; i++) {
    // find next pivot
    int pivot = find_dependency_pivot(a, indices, i, m, n, column);

    if (column == n) {
      break;
    }

    if (pivot != i) {
      std::swap(indices[static_cast<std::size_t>(i)],
                indices[static_cast<std::size_t>(pivot)]);
    }
    pivot = indices[static_cast<std::size_t>(i)];

    independent[static_cast<std::size_t>(pivot)] = true;

    // eliminate
    for (int j = i + 1; j < m; j++) {
      const int index = indices[static_cast<std::size_t>(j)];
      const double q = -a[index][column] / a[pivot][column];
      a[index][column] = 0;
      for (int k = column + 1; k < n; k++) {
        a[index][k] += a[pivot][k] * q;
      }
    }

    column++;
  }

  for (int j = i; j < m; j++) {
    independent[static_cast<std::size_t>(
        indices[static_cast<std::size_t>(j)])] = false;
  }

  return i;
}

int remove_linearly_dependent_rows(double** a, double** temp,
                                   std::vector<bool>& independent_rows, int m,
                                   int n) {
  // copy to temp
  copy_matrix(a, temp, m, n);

  const int count = compute_dependencies(temp, m, n, independent_rows);
  if (count == m) {
    return count;
  }

  // remove the rows
  int index = 0;
  for (int i = 0; i < m; i++) {
    if (independent_rows[static_cast<std::size_t>(i)]) {
      if (index < i) {
        for (int k = 0; k < n; k++) {
          a[index][k] = a[i][k];
        }
      }
      index++;
    }
  }

  return count;
}

// Applies the Householder reflection stored in column j of a to the columns
// right of it (part of qr_decomposition()).
void apply_householder_to_columns(double** a, int m, int n, int j,
                                  double beta) {
  for (int k = j + 1; k < n; k++) {
    double sum = 0;
    for (int i = j; i < m; i++) {
      sum += a[i][j] * a[i][k];
    }
    sum *= beta;

    for (int i = j; i < m; i++) {
      a[i][k] += a[i][j] * sum;
    }
  }
}

// Right-multiplies q with the Householder reflection stored in column j of a;
// for j == 0 it initializes q with it (part of qr_decomposition()).
void accumulate_householder_q(double** a, double** q, int m, int j,
                              double beta2) {
  if (j == 0) {
    for (int k = 0; k < m; k++) {
      for (int i = 0; i < m; i++) {
        q[k][i] = beta2 * a[k][0] * a[i][0];
      }

      q[k][k] += 1;
    }
  } else {
    for (int k = 0; k < m; k++) {
      double sum = 0;
      for (int i = j; i < m; i++) {
        sum += q[k][i] * a[i][j];
      }
      sum *= beta2;

      for (int i = j; i < m; i++) {
        q[k][i] += sum * a[i][j];
      }
    }
  }
}

// QR decomposition using Householder transformations.
bool qr_decomposition(double** a, int m, int n, double* d, double** q) {
  if (m < n) {
    return false;
  }

  for (int j = 0; j < n; j++) {
    // inner product of the first vector x of the (j,j) minor
    double inner_product_u = 0;
    for (int i = j + 1; i < m; i++) {
      inner_product_u = inner_product_u + a[i][j] * a[i][j];
    }
    const double inner_product = inner_product_u + (a[j][j] * a[j][j]);
    if (fuzzy_equals(inner_product, 0)) {
      // a zero column
      return false;
    }

    // alpha (norm of x with opposite signedness of x_1) and thus r_{j,j}
    const double alpha =
        (a[j][j] < 0 ? std::sqrt(inner_product) : -std::sqrt(inner_product));
    d[j] = alpha;

    const double beta = 1 / (alpha * a[j][j] - inner_product);

    // u = x - alpha * e_1
    // (u is a[j..m-1][j], the part of column j from the diagonal down)
    a[j][j] -= alpha;

    // left-multiply A_k with Q_k, thus obtaining a row of R and the A_{k+1}
    // for the next iteration
    apply_householder_to_columns(a, m, n, j, beta);

    // v = u/|u|
    inner_product_u += a[j][j] * a[j][j];
    const double beta2 = -2 / inner_product_u;

    // right-multiply Q with Q_k
    // Q_k = I - 2vv^T
    // Q * Q_k = Q - 2 * Q * vv^T
    accumulate_householder_q(a, q, m, j, beta2);
  }

  return true;
}

// The active-set loop gives up after this many iterations per constraint
// and variable, and not before this many in all.
constexpr std::int64_t solver_iterations_per_constraint = 8;
constexpr std::int64_t min_solver_iterations = 64;

}  // namespace

struct LayoutOptimizer::Constraint {
  Constraint(std::int32_t left_sum, std::int32_t right_sum, double bound,
             bool is_equality, std::int32_t constraint_index)
      : left(left_sum),
        right(right_sum),
        value(bound),
        index(constraint_index),
        equality(is_equality) {}

  double actual_value(const double* values) const {
    double result = 0;
    if (right >= 0) {
      result = values[right];
    }
    if (left >= 0) {
      result -= values[left];
    }
    return result;
  }

  std::int32_t left;
  std::int32_t right;
  double value;
  std::int32_t index;
  bool equality;
};

LayoutOptimizer::LayoutOptimizer(std::int32_t variable_count)
    : variable_count_(variable_count),

      temp1_(variable_count, variable_count),
      temp2_(variable_count, variable_count),
      ztrans_(variable_count, variable_count),
      q_(variable_count, variable_count) {}

LayoutOptimizer::~LayoutOptimizer() = default;

// Adds a constraint of the form
//   \sum_{i=left+1}^{right} x_i >=/= value, if left < right
//   -\sum_{i=right+1}^{left} x_i >=/= value, if left > right
// If \a equality is \c true, the constraint is an equality constraint.
void LayoutOptimizer::add_constraint(std::int32_t left, std::int32_t right,
                                     double value, bool equality) {
  constraints_.push_back(std::make_unique<Constraint>(
      left, right, value, equality,
      static_cast<std::int32_t>(constraints_.size())));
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

  const std::int32_t constraint_count =
      static_cast<std::int32_t>(constraints_.size()) + 1;

  // allocate the active constraint matrix and its transposed matrix
  active_matrix_ = Matrix(constraint_count, variable_count_);
  active_matrix_temp_ = Matrix(constraint_count, variable_count_);

  // add sum constraint
  add_constraint(-1, variable_count_ - 1, size, true);

  const bool success = solve_active_set(desired, values);

  // remove sum constraint
  constraints_.pop_back();

  active_matrix_ = Matrix();
  active_matrix_temp_ = Matrix();

  return success;
}

bool LayoutOptimizer::solve_active_set(const double* desired, double* values) {
  auto constraint_count = static_cast<std::int32_t>(constraints_.size());

  // our QP is supposed to be in this form:
  //   min_x 1/2x^TGx + x^Td
  //   s.t. a_i^Tx = b_i,  i \in E
  //        a_i^Tx >= b_i, i \in I

  // init our initial x
  std::vector<double> x(static_cast<std::size_t>(variable_count_));
  x[0] = values[0];
  for (int i = 1; i < variable_count_; i++) {
    x[static_cast<std::size_t>(i)] =
        values[i] + x[static_cast<std::size_t>(i - 1)];
  }

  // init d
  // Note that the values of d and of G result from rewriting the
  // ||x - desired|| we actually want to minimize.
  std::vector<double> d(static_cast<std::size_t>(variable_count_));
  for (int i = 0; i < variable_count_ - 1; i++) {
    d[static_cast<std::size_t>(i)] = desired[i + 1] - desired[i];
  }
  d[static_cast<std::size_t>(variable_count_ - 1)] =
      -desired[variable_count_ - 1];

  // init active set
  std::vector<Constraint*> active_constraints;
  active_constraints.reserve(static_cast<std::size_t>(constraint_count));

  for (std::int32_t i = 0; i < constraint_count; i++) {
    Constraint* constraint = constraints_[static_cast<std::size_t>(i)].get();
    const double actual_value = constraint->actual_value(x.data());
    if (fuzzy_equals(actual_value, constraint->value)) {
      active_constraints.push_back(constraint);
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
          (static_cast<std::int64_t>(constraint_count) + variable_count_));
  for (std::int64_t iteration = 0; iteration < max_iterations; iteration++) {
    // solve the QP:
    //   min_p 1/2p^TGp + g_k^Tp
    //   s.t. a_i^Tp = 0
    //   with a_i \in active_constraints
    //        g_k = Gx_k + d
    //        p = x - x_k

    auto active_count = static_cast<std::int32_t>(active_constraints.size());
    if (active_count == 0) {
      // no more active constraints
      return false;
    }

    // construct a matrix from the active constraints
    int am = active_count;
    const int an = variable_count_;
    std::vector<bool> independent_rows(static_cast<std::size_t>(active_count));
    fill_active_matrix(active_constraints, am, an);

    // active_matrix_ is sparse (at most 2 entries per row); the elimination
    // makes no use of that
    am = remove_linearly_dependent_rows(active_matrix_, active_matrix_temp_,
                                        independent_rows, am, an);

    // gxd = G * x + d
    std::vector<double> gxd(static_cast<std::size_t>(variable_count_));
    multiply_optimization_matrix_vector(x.data(), variable_count_, gxd.data());
    add_vectors(gxd.data(), d.data(), variable_count_);

    std::vector<double> p(static_cast<std::size_t>(variable_count_));
    if (!solve_sub_problem(gxd.data(), am, p.data())) {
      return false;
    }

    if (is_zero(p.data(), variable_count_)) {
      // compute Lagrange multipliers lambda_i
      // if lambda_i >= 0 for all i \in W^k \intersect inequality constraints
      // (the active inequality constraints), then we're done.
      // Otherwise remove the constraint with the smallest lambda_i
      // from the active set.
      // The derivation of the Lagrangian yields:
      //   \sum_{i \in W^k}(lambda_ia_i) = Gx_k + d
      // Which is an system we can solve:
      //   A^Tlambda = Gx_k + d

      const ActiveSetStep result = drop_negative_multiplier(
          active_constraints, independent_rows, gxd, am, x.data(), values);
      if (result != ActiveSetStep::proceed) {
        return result == ActiveSetStep::solved;
      }
    } else {
      step_towards_optimum(active_constraints, p.data(), x.data());
    }
  }

  // no optimum within the limit
  return false;
}

// Writes one row per active constraint into the active matrix: 1 for its
// right and -1 for its left variable.
void LayoutOptimizer::fill_active_matrix(
    const std::vector<Constraint*>& active_constraints, int am, int an) {
  auto active_count = static_cast<std::int32_t>(active_constraints.size());
  zero_matrix(active_matrix_, am, an);

  for (std::int32_t i = 0; i < active_count; i++) {
    Constraint* constraint = active_constraints[static_cast<std::size_t>(i)];
    if (constraint->right >= 0) {
      active_matrix_[i][constraint->right] = 1;
    }
    if (constraint->left >= 0) {
      active_matrix_[i][constraint->left] = -1;
    }
  }
}

// Computes the Lagrange multipliers of the active constraints and removes the
// inequality constraint with the smallest negative one from the active set.
// Writes the result and reports solved when there is none.
LayoutOptimizer::ActiveSetStep LayoutOptimizer::drop_negative_multiplier(
    std::vector<Constraint*>& active_constraints,
    const std::vector<bool>& independent_rows, const std::vector<double>& gxd,
    int am, const double* x, double* values) {
  auto active_count = static_cast<std::int32_t>(active_constraints.size());
  const int an = variable_count_;

  // A^T is over-determined, hence we need to reduce the number of
  // rows before we can solve it.
  std::vector<bool> independent_columns(static_cast<std::size_t>(an));
  double** aa = temp1_;
  transpose_matrix(active_matrix_, aa, am, an);
  const int aam =
      remove_linearly_dependent_rows(aa, temp2_, independent_columns, an, am);
  const int aan = am;
  if (aam != aan) {
    // This should not happen, since A has full row rank.
    return ActiveSetStep::failed;
  }

  // also reduce the number of rows on the right hand side
  std::vector<double> lambda(static_cast<std::size_t>(aam));
  int index = 0;
  for (int i = 0; i < an; i++) {
    if (independent_columns[static_cast<std::size_t>(i)]) {
      lambda[static_cast<std::size_t>(index++)] =
          gxd[static_cast<std::size_t>(i)];
    }
  }

  const bool success = solve_equations(aa, aam, lambda.data());
  if (!success) {
    // Impossible, since we've removed all linearly dependent rows.
    return ActiveSetStep::failed;
  }

  // find min lambda_i (only, if it's < 0, though)
  double min_lambda = 0;
  int min_index = -1;
  index = 0;
  for (int i = 0; i < active_count; i++) {
    if (independent_rows[static_cast<std::size_t>(i)]) {
      Constraint* constraint = active_constraints[static_cast<std::size_t>(i)];
      if (!constraint->equality) {
        if (lambda[static_cast<std::size_t>(index)] < min_lambda) {
          min_lambda = lambda[static_cast<std::size_t>(index)];
          min_index = i;
        }
      }

      index++;
    }
  }

  // if the min lambda is >= 0, we're done
  if (min_index < 0 || fuzzy_equals(min_lambda, 0)) {
    set_result(x, values);
    return ActiveSetStep::solved;
  }

  // remove i from the active set
  active_constraints.erase(active_constraints.begin() + min_index);
  return ActiveSetStep::proceed;
}

// Moves x along p as far as the inactive constraints allow; the constraint
// that stops it short of the full step joins the active set.
void LayoutOptimizer::step_towards_optimum(
    std::vector<Constraint*>& active_constraints, const double* p,
    double* x) const {
  auto constraint_count = static_cast<std::int32_t>(constraints_.size());

  // compute alpha_k
  double alpha = 1;
  int barrier = -1;
  // if alpha_k < 1, add a barrier constraint to W^k
  for (std::int32_t i = 0; i < constraint_count; i++) {
    Constraint* constraint = constraints_[static_cast<std::size_t>(i)].get();
    if (std::ranges::find(active_constraints, constraint) !=
        active_constraints.end()) {
      continue;
    }

    const double divider = constraint->actual_value(p);
    if (divider > 0 || fuzzy_equals(divider, 0)) {
      continue;
    }

    // (b_i - a_i^Tx_k) / a_i^Tp_k
    double alpha_i = constraint->value - constraint->actual_value(x);
    alpha_i /= divider;
    if (alpha_i < alpha) {
      alpha = alpha_i;
      barrier = i;
    }
  }

  if (alpha < 1) {
    active_constraints.push_back(
        constraints_[static_cast<std::size_t>(barrier)].get());
  }

  // x += p * alpha;
  add_vectors_scaled(x, p, alpha, variable_count_);
}

bool LayoutOptimizer::solve_sub_problem(const double* d, int am, double* p) {
  // We have to solve the QP subproblem:
  //   min_p 1/2p^TGp + d^Tp
  //   s.t. a_i^Tp = 0
  //   with a_i \in active_constraints
  //
  // We use the null space method, i.e. we find matrices Y and Z, such that
  // AZ = 0 and [Y Z] is regular. Then with
  //   p = Yp_Y + Zp_z
  // we get
  //   p_Y = 0
  // and
  //  (Z^TGZ)p_Z = -(Z^TYp_Y + Z^Tg) = -Z^Td
  // which is a linear equation system, which we can solve.

  const int an = variable_count_;

  // we get Y and Z by QR decomposition of A^T
  std::vector<double> temp_d(static_cast<std::size_t>(am));
  double** const q = q_;
  transpose_matrix(active_matrix_, temp1_, am, an);
  bool success = qr_decomposition(temp1_, an, am, temp_d.data(), q);
  if (!success) {
    // the QR decomposition failed
    return false;
  }

  // Z is the (1, m + 1) minor of Q
  const int zm = an;
  const int zn = an - am;
  std::vector<double*> z(static_cast<std::size_t>(zm));
  for (int i = 0; i < zm; i++) {
    z[static_cast<std::size_t>(i)] = q[i] + am;
  }

  // solve (Z^TGZ)p_Z = -Z^Td

  // Z^T
  transpose_matrix(z.data(), ztrans_, zm, zn);
  // rhs: -Z^T * d;
  std::vector<double> pz(static_cast<std::size_t>(zm));
  multiply_matrix_vector(ztrans_, d, zn, zm, pz.data());
  negate_vector(pz.data(), zn);

  // temp2_ = Ztrans * G * Z
  multiply_optimization_matrix_matrix(z.data(), an, zn, temp1_);
  multiply_matrices(ztrans_, temp1_, temp2_, zn, zm, zn);

  success = solve_equations(temp2_, zn, pz.data());
  if (!success) {
    // the system for p_Z cannot be solved
    return false;
  }

  // p = Z * pz;
  multiply_matrix_vector(z.data(), pz.data(), zm, zn, p);

  return true;
}

void LayoutOptimizer::set_result(const double* x, double* values) const {
  values[0] = x[0];
  for (int i = 1; i < variable_count_; i++) {
    values[i] = x[i] - x[i - 1];
  }
}

// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)

}  // namespace ngui::layout::details
