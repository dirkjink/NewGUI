/*
 * Copyright 2006, Haiku Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/OneElementLayouter.h
 * (commit b1d497bb69).
 */
#pragma once

#include <libngui/layout/private/layouter.hpp>

#include <cstdint>
#include <memory>

namespace ngui::layout::details {

class OneElementLayouter : public Layouter {
 public:
  OneElementLayouter();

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
  class MyLayoutInfo;

  float min_{0};
  float max_;
  float preferred_{0};
};

}  // namespace ngui::layout::details
