/*
 * Copyright 2011, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/CollapsingLayouter.h
 * (commit b1d497bb69).
 */
#pragma once

#include <memory>
#include <vector>

#include <libngui/layout/private/layouter.hpp>

namespace ngui::layout::details {

/* This layouter wraps either a Compound, Simple or OneElement layouter, and
 * removes elements which have no constraints, or min/max constraints of
 * size_unset. The child layouter is given only the constraints for the
 * remaining elements. When using the LayoutInfo of this layouter,
 * collapsed (removed) elements are given no space on screen.
 */
class CollapsingLayouter : public Layouter {
 public:
  CollapsingLayouter(int32 element_count, float spacing);
  virtual ~CollapsingLayouter();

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
  class ProxyLayoutInfo;
  struct Constraint;
  struct ElementInfo;

  void validate_layouter();
  Layouter* create_layouter();
  void do_collapse();
  void pass_on_constraints();
  void pass_on_constraints(int32 position, const Constraint* c);
  void set_weights();

  int32 element_count_;
  std::vector<ElementInfo> elements_;
  int32 valid_element_count_;
  bool have_multi_element_constraints_;
  float spacing_;
  std::unique_ptr<Layouter> layouter_;
};

}  // namespace ngui::layout::details
