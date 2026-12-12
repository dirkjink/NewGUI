/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ViewLayoutItem.h (commit
 * b1d497bb69). Internal: the item Layout::add_view() makes for a view.
 */
#pragma once

#include <libngui/layout/layout_item.hpp>

namespace ngui::layout::details {

class ViewLayoutItem : public LayoutItem {
 public:
  ViewLayoutItem(View* view);
  ~ViewLayoutItem() override;

  gfx::Size min_size() override;
  gfx::Size max_size() override;
  gfx::Size preferred_size() override;
  layout::Alignment alignment() override;

  void set_explicit_min_size(gfx::Size size) override;
  void set_explicit_max_size(gfx::Size size) override;
  void set_explicit_preferred_size(gfx::Size size) override;
  void set_explicit_alignment(layout::Alignment alignment) override;

  bool is_visible() override;
  void set_visible(bool visible) override;

  gfx::Rect frame() override;
  void set_frame(gfx::Rect frame) override;

  bool has_height_for_width() override;
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;

  View* view() override;

  void relayout(bool immediate = false) override;

 protected:
  void layout_invalidated(bool children) override;
  void ancestor_visibility_changed(bool shown) override;

 private:
  View* view_;
  bool ancestors_visible_{true};
};

}  // namespace ngui::layout::details
