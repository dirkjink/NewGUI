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

#include <memory>

#include <libngui/layout/private/layouter.hpp>

namespace ngui::layout::details {

class OneElementLayouter : public Layouter {
 public:
  OneElementLayouter();
  virtual ~OneElementLayouter();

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

  float min_;
  float max_;
  float preferred_;
};

}  // namespace ngui::layout::details
