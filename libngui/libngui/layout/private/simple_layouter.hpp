/*
 * Copyright 2006-2007, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/SimpleLayouter.h (commit
 * b1d497bb69).
 *
 * Layouter implementation that can handle simple layout constraints
 * (restricting one element) only.
 */
#pragma once

#include <memory>
#include <vector>

#include <libngui/layout/private/layouter.hpp>

namespace ngui::layout::details {

class SimpleLayouter : public Layouter {
 public:
  SimpleLayouter(std::int32_t element_count, float spacing);
  virtual ~SimpleLayouter();

  virtual void add_constraints(std::int32_t element, std::int32_t length,
                               float min, float max, float preferred);
  virtual void set_weight(std::int32_t element, float weight);

  virtual float min_size();
  virtual float max_size();
  virtual float preferred_size();

  virtual std::unique_ptr<LayoutInfo> create_layout_info();

  virtual void layout(LayoutInfo& layout_info, float size);

  virtual std::unique_ptr<Layouter> clone_layouter();

  static void distribute_size(std::int32_t size, const float weights[],
                              std::int32_t sizes[], std::int32_t count);

 private:
  class ElementLayoutInfo;
  class ElementInfo;
  class MyLayoutInfo;

  static std::int64_t calculate_sum_weight(
      std::vector<ElementInfo*>& element_infos);

  void validate_min_max();
  void layout_max();
  void layout_standard();

 private:
  std::int32_t element_count_;
  std::int32_t spacing_;
  std::vector<ElementInfo> elements_;
  std::int32_t min_;
  std::int32_t max_;
  std::int32_t preferred_;
  bool min_max_valid_;
  MyLayoutInfo* layout_info_;
};

}  // namespace ngui::layout::details
