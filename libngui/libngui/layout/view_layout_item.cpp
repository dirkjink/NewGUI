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

#include <libngui/view.hpp>

namespace ngui::layout::details {

ViewLayoutItem::ViewLayoutItem(BView* view)
    : view_(view), ancestors_visible_(true) {}

ViewLayoutItem::~ViewLayoutItem() {}

gfx::Size ViewLayoutItem::min_size() { return view_->MinSize(); }

gfx::Size ViewLayoutItem::max_size() { return view_->MaxSize(); }

gfx::Size ViewLayoutItem::preferred_size() { return view_->PreferredSize(); }

BAlignment ViewLayoutItem::alignment() { return view_->LayoutAlignment(); }

void ViewLayoutItem::set_explicit_min_size(gfx::Size size) {
  view_->SetExplicitMinSize(size);
}

void ViewLayoutItem::set_explicit_max_size(gfx::Size size) {
  view_->SetExplicitMaxSize(size);
}

void ViewLayoutItem::set_explicit_preferred_size(gfx::Size size) {
  view_->SetExplicitPreferredSize(size);
}

void ViewLayoutItem::set_explicit_alignment(BAlignment alignment) {
  view_->SetExplicitAlignment(alignment);
}

bool ViewLayoutItem::is_visible() {
  int show_level = view_->fHideLevel;
  return show_level - (ancestors_visible_ ? 0 : 1) <= 0;
}

void ViewLayoutItem::set_visible(bool visible) {
  if (visible != is_visible()) {
    if (visible) {
      view_->Show();
    } else {
      view_->Hide();
    }
  }
}

gfx::Rect ViewLayoutItem::frame() { return view_->Frame(); }

void ViewLayoutItem::set_frame(gfx::Rect frame) {
  view_->MoveTo(frame.left_top());
  view_->ResizeTo(frame.width(), frame.height());
}

bool ViewLayoutItem::has_height_for_width() {
  return view_->HasHeightForWidth();
}

void ViewLayoutItem::get_height_for_width(float width, float* min, float* max,
                                          float* preferred) {
  view_->GetHeightForWidth(width, min, max, preferred);
}

BView* ViewLayoutItem::view() { return view_; }

void ViewLayoutItem::relayout(bool immediate) {
  if (immediate) {
    view_->Layout(false);
  } else {
    view_->Relayout();
  }
}

void ViewLayoutItem::layout_invalidated(bool children) {
  view_->InvalidateLayout(children);
}

void ViewLayoutItem::ancestor_visibility_changed(bool shown) {
  if (ancestors_visible_ == shown) {
    return;
  }

  ancestors_visible_ = shown;
  if (shown) {
    view_->Show();
  }
  if (!shown) {
    view_->Hide();
  }
}

}  // namespace ngui::layout::details
