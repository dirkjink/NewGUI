/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/layout/abstract_layout.hpp>
#include <libngui/layout/layout_utils.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace ngui::test {

// A layout for the tests of the layout machinery: every visible item is
// aligned in the whole layout area, on top of each other. Its minimum and
// preferred sizes are the largest of its items'; it records its hooks.
class StackLayout : public layout::AbstractLayout {
 public:
  gfx::Size base_min_size() override {
    gfx::Size size = {0, 0};
    for (std::int32_t i = 0; i < count_items(); i++) {
      if (!item_at(i)->is_visible()) {
        continue;
      }
      const gfx::Size min = item_at(i)->min_size();
      size = {std::max(size.w, min.w), std::max(size.h, min.h)};
    }
    return size;
  }

  gfx::Size base_preferred_size() override {
    gfx::Size size = {0, 0};
    for (std::int32_t i = 0; i < count_items(); i++) {
      if (!item_at(i)->is_visible()) {
        continue;
      }
      const gfx::Size preferred = item_at(i)->preferred_size();
      size = {std::max(size.w, preferred.w), std::max(size.h, preferred.h)};
    }
    return size;
  }

  int layouts = 0;
  int invalidations = 0;
  std::vector<std::string> events;

 protected:
  void do_layout() override {
    layouts++;
    // a frame hook may destroy the owner and this layout (ADR-150)
    const std::weak_ptr<const bool> alive = life_sign();
    for (std::int32_t i = 0; !alive.expired() && i < count_items(); i++) {
      if (item_at(i)->is_visible()) {
        item_at(i)->align_in_frame(layout_area());
      }
    }
  }

  bool item_added(layout::LayoutItem* /*item*/,
                  std::int32_t at_index) override {
    events.push_back("added " + std::to_string(at_index));
    return true;
  }

  void item_removed(layout::LayoutItem* /*item*/,
                    std::int32_t from_index) override {
    events.push_back("removed " + std::to_string(from_index));
  }

  void layout_invalidated(bool /*children*/) override { invalidations++; }
};

}  // namespace ngui::test
