/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/abstract_layout_item.hpp>

#include <cmath>

namespace ngui::test {

// An item whose height depends on its width, as wrapped text: it needs
// 2000 / width pixels (rounded up), at least 20 wide.
class WrapItem : public layout::AbstractLayoutItem {
 public:
  gfx::Size base_min_size() override { return {20, 0}; }

  bool has_height_for_width() override { return true; }

  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override {
    const float height = std::ceil(2000 / width);
    if (min != nullptr) {
      *min = height;
    }
    if (max != nullptr) {
      *max = height;
    }
    if (preferred != nullptr) {
      *preferred = height;
    }
  }

  bool is_visible() override { return visible; }

  void set_visible(bool shown) override { visible = shown; }

  gfx::Rect frame() override { return area; }

  void set_frame(gfx::Rect new_frame) override { area = new_frame; }

  gfx::Rect area = {0, 0, 0, 0};
  bool visible = true;
};

}  // namespace ngui::test
