/*
 * Copyright 2010, Haiku, Inc.
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ViewLayoutItem.cpp (commit
 * b1d497bb69), without archiving.
 */

#include <libngui/layout/private/view_layout_item.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/view.hpp>

namespace ngui::layout::details {

ViewLayoutItem::ViewLayoutItem(View* view) : view_(view) {}

gfx::Size ViewLayoutItem::min_size() { return view_->min_size(); }

gfx::Size ViewLayoutItem::max_size() { return view_->max_size(); }

gfx::Size ViewLayoutItem::preferred_size() { return view_->preferred_size(); }

layout::Alignment ViewLayoutItem::alignment() {
  return view_->layout_alignment();
}

void ViewLayoutItem::set_explicit_min_size(gfx::Size size) {
  view_->set_explicit_min_size(size);
}

void ViewLayoutItem::set_explicit_max_size(gfx::Size size) {
  view_->set_explicit_max_size(size);
}

void ViewLayoutItem::set_explicit_preferred_size(gfx::Size size) {
  view_->set_explicit_preferred_size(size);
}

void ViewLayoutItem::set_explicit_alignment(layout::Alignment alignment) {
  view_->set_explicit_alignment(alignment);
}

bool ViewLayoutItem::is_visible() {
  const int show_level = view_->hide_level_;
  return show_level - (ancestors_visible_ ? 0 : 1) <= 0;
}

void ViewLayoutItem::set_visible(bool visible) {
  if (visible != is_visible()) {
    if (visible) {
      view_->show();
    } else {
      view_->hide();
    }
  }
}

gfx::Rect ViewLayoutItem::frame() { return view_->frame(); }

void ViewLayoutItem::set_frame(gfx::Rect frame) {
  // Nothing after this call: a frame hook of the view may take it out of
  // its parent, which destroys this item.
  view_->move_and_resize_to(frame);
}

bool ViewLayoutItem::has_height_for_width() {
  return view_->has_height_for_width();
}

void ViewLayoutItem::get_height_for_width(float width, float* min, float* max,
                                          float* preferred) {
  view_->get_height_for_width(width, min, max, preferred);
}

View* ViewLayoutItem::view() { return view_; }

void ViewLayoutItem::relayout(bool immediate) {
  if (immediate) {
    view_->layout(false);
  } else {
    view_->relayout();
  }
}

void ViewLayoutItem::layout_invalidated(bool children) {
  view_->invalidate_layout(children);
}

void ViewLayoutItem::ancestor_visibility_changed(bool shown) {
  if (ancestors_visible_ == shown) {
    return;
  }

  ancestors_visible_ = shown;
  if (shown) {
    view_->show();
  }
  if (!shown) {
    view_->hide();
  }
}

}  // namespace ngui::layout::details
