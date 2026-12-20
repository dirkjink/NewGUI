/*
 * Copyright 2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/LayoutOptimizer.h (commit
 * b1d497bb69).
 */
#pragma once

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace ngui::layout::details {

static const double equals_epsilon = 0.000001;

// A matrix as Haiku's double**: row pointers into one block of values.
class Matrix {
 public:
  explicit Matrix(int m = 0, int n = 0);
  Matrix(const Matrix&) = delete;
  // Moving keeps the rows valid: the vector's block moves with it.
  Matrix(Matrix&&) = default;
  Matrix& operator=(const Matrix&) = delete;
  Matrix& operator=(Matrix&&) = default;
  ~Matrix() = default;

  // NOLINTNEXTLINE(google-explicit-constructor): the ported solver passes
  // the matrix where Haiku passes its double**
  operator double**();

 private:
  std::vector<double> values_;
  std::vector<double*> rows_;
};

class LayoutOptimizer {
 public:
  explicit LayoutOptimizer(std::int32_t variable_count);
  ~LayoutOptimizer();
  LayoutOptimizer(const LayoutOptimizer&) = delete;
  LayoutOptimizer& operator=(const LayoutOptimizer&) = delete;
  LayoutOptimizer(LayoutOptimizer&&) = delete;
  LayoutOptimizer& operator=(LayoutOptimizer&&) = delete;

  void add_constraint(std::int32_t left, std::int32_t right, double value,
                      bool equality);
  // false, and nothing copied, without another optimizer or for one with
  // another number of variables.
  [[nodiscard]] bool add_constraints_from(const LayoutOptimizer* other);
  void remove_all_constraints();

  [[nodiscard]] bool solve(const double* desired, double size, double* values);

 private:
  struct Constraint;

  // Outcome of one active-set iteration.
  enum class ActiveSetStep { proceed, failed, solved };

  bool solve_active_set(const double* desired, double* values);
  void fill_active_matrix(const std::vector<Constraint*>& active_constraints,
                          int am, int an);
  ActiveSetStep drop_negative_multiplier(
      std::vector<Constraint*>& active_constraints,
      const std::vector<bool>& independent_rows, const std::vector<double>& gxd,
      int am, const double* x, double* values);
  void step_towards_optimum(std::vector<Constraint*>& active_constraints,
                            const double* p, double* x) const;
  bool solve_sub_problem(const double* d, int am, double* p);
  void set_result(const double* x, double* values) const;

  std::int32_t variable_count_;
  std::vector<std::unique_ptr<Constraint>> constraints_;
  Matrix temp1_;
  Matrix temp2_;
  Matrix ztrans_;
  Matrix q_;
  Matrix active_matrix_;
  Matrix active_matrix_temp_;
};

inline bool fuzzy_equals(double a, double b) {
  return std::fabs(a - b) < equals_epsilon;
}

}  // namespace ngui::layout::details
