/*
 * Copyright 2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/ComplexLayouter.h (commit
 * b1d497bb69).
 *
 * Layouter implementation that can handle complex constraints.
 */
#pragma once

#include <libngui/layout/private/layouter.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ngui::layout::details {

class LayoutOptimizer;

class ComplexLayouter : public Layouter {
 public:
  ComplexLayouter(std::int32_t element_count, float spacing);
  ~ComplexLayouter() override;
  ComplexLayouter(const ComplexLayouter&) = delete;
  ComplexLayouter& operator=(const ComplexLayouter&) = delete;
  ComplexLayouter(ComplexLayouter&&) = delete;
  ComplexLayouter& operator=(ComplexLayouter&&) = delete;

  void add_constraints(std::int32_t element, std::int32_t length, float min,
                       float max, float preferred) override;
  void set_weight(std::int32_t element, float weight) override;

  float min_size() override;
  float max_size() override;
  float preferred_size() override;

  [[nodiscard]] std::unique_ptr<LayoutInfo> create_layout_info() override;

  void layout(LayoutInfo& result_info, float size) override;

  [[nodiscard]] std::unique_ptr<Layouter> clone_layouter() override;

 private:
  class MyLayoutInfo;
  struct Constraint;

  // Upper bounds of differences of the sums c[0..n]: entry
  // (a, b) bounds c[b] - c[a] (infinite: none).
  using Distances = std::vector<std::int64_t>;

  [[nodiscard]] bool layout_elements(std::int32_t size,
                                     const Distances& distances,
                                     std::span<std::int32_t> sizes);
  void add_optimizer_constraints();
  void add_optimizer_constraint(const Constraint* constraint);
  [[nodiscard]] bool satisfies_constraints(
      std::span<const std::int32_t> sizes) const;
  [[nodiscard]] bool satisfies_constraints_sums(
      std::span<const std::int32_t> sum_values) const;

  void validate_layout();
  void add_bound(Distances& distances, std::int32_t from, std::int32_t to,
                 std::int64_t bound) const;
  [[nodiscard]] std::int64_t distance(const Distances& distances,
                                      std::int32_t from, std::int32_t to) const;

  Constraint* new_constraint(std::int32_t start, std::int32_t end,
                             std::int32_t min, std::int32_t max);

  std::int32_t element_count_;
  std::int32_t spacing_;
  // per end element, a list by start; the constraints are owned by
  // constraint_storage_
  std::vector<Constraint*> constraints_;
  std::vector<std::unique_ptr<Constraint>> constraint_storage_;
  std::vector<float> weights_;
  Distances distances_;
  std::unique_ptr<LayoutOptimizer> optimizer_;
  float min_{0};
  float max_{0};
  std::int32_t unlimited_;
  bool min_max_valid_{false};
  bool optimizer_constraints_added_{false};
};

}  // namespace ngui::layout::details
