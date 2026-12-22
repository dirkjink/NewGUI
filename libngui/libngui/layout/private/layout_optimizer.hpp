/*
 * Copyright 2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/LayoutOptimizer.h (commit
 * b1d497bb69); the subproblems are solved in another way, see the source file.
 */
#pragma once

#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ngui::layout::details {

constexpr double equals_epsilon = 0.000001;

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

  // The variables that the active constraints hold together (LayoutOptimizer's
  // comment in the source file).
  struct Groups;

  // Outcome of one active-set iteration.
  enum class ActiveSetStep { proceed, failed, solved };

  [[nodiscard]] bool solve_active_set(std::span<const double> desired,
                                      std::span<double> values);
  [[nodiscard]] Groups group_variables(
      std::span<Constraint* const> active_constraints) const;
  [[nodiscard]] static ActiveSetStep drop_negative_multiplier(
      std::vector<Constraint*>& active_constraints,
      const std::vector<bool>& independent, std::span<const double> gradient);
  // Whether x moved the whole way.
  [[nodiscard]] bool step_towards_optimum(
      std::vector<Constraint*>& active_constraints, std::span<const double> p,
      std::span<double> x) const;

  std::int32_t variable_count_;
  std::vector<std::unique_ptr<Constraint>> constraints_;
};

inline bool fuzzy_equals(double a, double b) {
  return std::fabs(a - b) < equals_epsilon;
}

}  // namespace ngui::layout::details
