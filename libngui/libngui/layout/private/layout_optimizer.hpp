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
#include <memory>
#include <vector>

#include <libngui/support_defs.hpp>

namespace ngui::layout::details {

static const double equals_epsilon = 0.000001;

// A matrix as Haiku's double**: row pointers into one block of values.
class Matrix {
 public:
  Matrix(int m = 0, int n = 0);
  Matrix(const Matrix&) = delete;
  Matrix(Matrix&&) = default;
  Matrix& operator=(const Matrix&) = delete;
  Matrix& operator=(Matrix&&) = default;
  // Moving keeps the rows valid: the vector's
  // block moves with it.

  operator double**();

 private:
  std::vector<double> values_;
  std::vector<double*> rows_;
};

class LayoutOptimizer {
 public:
  LayoutOptimizer(std::int32_t variable_count);
  ~LayoutOptimizer();

  std::unique_ptr<LayoutOptimizer> clone() const;

  bool add_constraint(std::int32_t left, std::int32_t right, double value,
                      bool equality);
  bool add_constraints_from(const LayoutOptimizer* solver);
  void remove_all_constraints();

  bool solve(const double* desired, double size, double* values);

 private:
  bool solve_active_set(const double* desired, double* values);
  bool solve_sub_problem(const double* d, int am, double* p);
  void set_result(const double* x, double* values);

  struct Constraint;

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
