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

#include <libngui/layout/private/layouter.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace ngui::layout::details {

// This layouter wraps a ComplexLayouter, SimpleLayouter or
// OneElementLayouter and removes elements which have no constraints, or
// min/max constraints of size_unset. The child layouter is given only the
// constraints for the remaining elements. When using the LayoutInfo of this
// layouter, collapsed (removed) elements are given no space on screen.
class CollapsingLayouter : public Layouter {
 public:
  CollapsingLayouter(std::int32_t element_count, float spacing);
  ~CollapsingLayouter() override;
  CollapsingLayouter(const CollapsingLayouter&) = delete;
  CollapsingLayouter& operator=(const CollapsingLayouter&) = delete;
  CollapsingLayouter(CollapsingLayouter&&) = delete;
  CollapsingLayouter& operator=(CollapsingLayouter&&) = delete;

  void add_constraints(std::int32_t element, std::int32_t length, float min,
                       float max, float preferred) override;
  void set_weight(std::int32_t element, float weight) override;

  float min_size() override;
  float max_size() override;
  float preferred_size() override;

  [[nodiscard]] std::unique_ptr<LayoutInfo> create_layout_info() override;

  void layout(LayoutInfo& layout_info, float size) override;

  [[nodiscard]] std::unique_ptr<Layouter> clone_layouter() override;

 private:
  class ProxyLayoutInfo;
  struct Constraint;
  struct ElementInfo;

  void validate_layouter();
  Layouter* create_layouter();
  void do_collapse();
  void pass_on_constraints();
  void pass_on_constraints(std::int32_t position, const Constraint* c);
  void set_weights();

  std::int32_t element_count_;
  std::vector<ElementInfo> elements_;
  std::int32_t valid_element_count_{0};
  bool have_multi_element_constraints_{false};
  float spacing_;
  std::unique_ptr<Layouter> layouter_;
};

}  // namespace ngui::layout::details
