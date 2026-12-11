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
  ComplexLayouter(int32 element_count, float spacing);
  virtual ~ComplexLayouter();

  virtual void add_constraints(int32 element, int32 length, float min,
                               float max, float preferred);
  virtual void set_weight(int32 element, float weight);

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
  using Distances = std::vector<int64>;

  bool layout_elements(int32 size, const Distances& distances, int32* sizes);
  bool add_optimizer_constraints();
  bool satisfies_constraints(int32* sizes) const;
  bool satisfies_constraints_sums(int32* sums) const;

  void validate_layout();
  void add_bound(Distances& distances, int32 from, int32 to, int64 bound) const;
  int64 distance(const Distances& distances, int32 from, int32 to) const;

  Constraint* new_constraint(int32 start, int32 end, int32 min, int32 max);

 private:
  int32 element_count_;
  int32 spacing_;
  std::vector<Constraint*> constraints_;
  // per end element, a list by start
  std::vector<std::unique_ptr<Constraint>> constraint_storage_;
  std::vector<float> weights_;
  Distances distances_;
  std::unique_ptr<LayoutOptimizer> optimizer_;
  float min_;
  float max_;
  int32 unlimited_;
  bool min_max_valid_;
  bool optimizer_constraints_added_;
};

}  // namespace ngui::layout::details
