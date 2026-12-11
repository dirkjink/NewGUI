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

#include <memory>
#include <vector>

#include <libngui/layout/private/layouter.hpp>

namespace ngui::layout::details {

class LayoutOptimizer;

class ComplexLayouter : public Layouter {
 public:
  ComplexLayouter(std::int32_t element_count, float spacing);
  virtual ~ComplexLayouter();

  virtual void add_constraints(std::int32_t element, std::int32_t length,
                               float min, float max, float preferred);
  virtual void set_weight(std::int32_t element, float weight);

  virtual float min_size();
  virtual float max_size();
  virtual float preferred_size();

  virtual std::unique_ptr<LayoutInfo> create_layout_info();

  virtual void layout(LayoutInfo& layout_info, float size);

  virtual std::unique_ptr<Layouter> clone_layouter();

 private:
  class MyLayoutInfo;
  struct Constraint;

  // Upper bounds of differences of the sums c[0..n]: entry
  // (a, b) bounds c[b] - c[a] (infinite: none).
  using Distances = std::vector<std::int64_t>;

  bool layout_elements(std::int32_t size, const Distances& distances,
                       std::int32_t* sizes);
  bool add_optimizer_constraints();
  bool satisfies_constraints(std::int32_t* sizes) const;
  bool satisfies_constraints_sums(std::int32_t* sums) const;

  void validate_layout();
  void add_bound(Distances& distances, std::int32_t from, std::int32_t to,
                 std::int64_t bound) const;
  std::int64_t distance(const Distances& distances, std::int32_t from,
                        std::int32_t to) const;

  Constraint* new_constraint(std::int32_t start, std::int32_t end,
                             std::int32_t min, std::int32_t max);

 private:
  std::int32_t element_count_;
  std::int32_t spacing_;
  std::vector<Constraint*> constraints_;
  // per end element, a list by start
  std::vector<std::unique_ptr<Constraint>> constraint_storage_;
  std::vector<float> weights_;
  Distances distances_;
  std::unique_ptr<LayoutOptimizer> optimizer_;
  float min_;
  float max_;
  std::int32_t unlimited_;
  bool min_max_valid_;
  bool optimizer_constraints_added_;
};

}  // namespace ngui::layout::details
