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

#include <libngui/layout/private/layouter.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ngui::layout::details {

class SimpleLayouter : public Layouter {
 public:
  SimpleLayouter(std::int32_t element_count, float spacing);
  ~SimpleLayouter() override;
  SimpleLayouter(const SimpleLayouter&) = delete;
  SimpleLayouter& operator=(const SimpleLayouter&) = delete;
  SimpleLayouter(SimpleLayouter&&) = delete;
  SimpleLayouter& operator=(SimpleLayouter&&) = delete;

  void add_constraints(std::int32_t element, std::int32_t length, float min,
                       float max, float preferred) override;
  void set_weight(std::int32_t element, float weight) override;

  float min_size() override;
  float max_size() override;
  float preferred_size() override;

  [[nodiscard]] std::unique_ptr<LayoutInfo> create_layout_info() override;

  void layout(LayoutInfo& layout_info, float size) override;

  [[nodiscard]] std::unique_ptr<Layouter> clone_layouter() override;

  static void distribute_size(std::int32_t size, std::span<const float> weights,
                              std::span<std::int32_t> sizes);

 private:
  class ElementLayoutInfo;
  class ElementInfo;
  class MyLayoutInfo;

  static std::int64_t calculate_sum_weight(
      std::vector<ElementInfo*>& element_infos);

  [[nodiscard]] std::int32_t total_spacing() const;
  void validate_min_max();
  void layout_max();
  void layout_standard();

  std::int32_t element_count_;
  std::int32_t spacing_;
  std::vector<ElementInfo> elements_;
  std::int32_t min_{0};
  std::int32_t max_;
  std::int32_t preferred_{0};
  bool min_max_valid_{false};
  MyLayoutInfo* layout_info_{nullptr};
};

}  // namespace ngui::layout::details
