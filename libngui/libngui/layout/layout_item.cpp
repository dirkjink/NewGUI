// SPDX-FileCopyrightText: 2010-2012 Haiku, Inc.
// SPDX-FileCopyrightText: 2006 Ingo Weinhold <bonefish@cs.tu-berlin.de>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/LayoutItem.cpp (commit b1d497bb69),
// without archiving. remove_self() hands the item back (NewGUI: the layout
// owns its items).

#include <libngui/layout/layout_item.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace ngui::layout {

LayoutItem::LayoutItem() = default;

LayoutItem::~LayoutItem() = default;

Layout* LayoutItem::layout() { return layout_; }

const Layout* LayoutItem::layout() const { return layout_; }

std::unique_ptr<LayoutItem> LayoutItem::remove_self() {
  return layout() != nullptr ? layout()->remove_item(this) : nullptr;
}

std::unique_ptr<View> LayoutItem::take_view(std::unique_ptr<View> view) {
  if (view == nullptr || view.get() != this->view() ||
      view->parent() != nullptr || layout_ != nullptr ||
      removed_view_ != nullptr) {
    return view;
  }

  removed_view_ = std::move(view);
  return nullptr;
}

void LayoutItem::set_explicit_size(gfx::Size size) {
  set_explicit_min_size(size);
  set_explicit_max_size(size);
  set_explicit_preferred_size(size);
}

bool LayoutItem::has_height_for_width() {
  // no "height for width" by default
  return false;
}

void LayoutItem::get_height_for_width(float /* width*/, float* /* min*/,
                                      float* /* max*/, float* /* preferred*/) {
  // no "height for width" by default
}

View* LayoutItem::view() { return nullptr; }

void LayoutItem::invalidate_layout(bool children) {
  layout_invalidated(children);
  if (layout_ != nullptr) {
    layout_->invalidate_layout(children);
  }
}

void LayoutItem::relayout(bool immediate) {
  View* target = view();
  if ((target != nullptr) && !immediate) {
    target->relayout();
  } else if ((target != nullptr) && immediate) {
    target->layout(false);
  }
}

void* LayoutItem::layout_data() const { return layout_data_; }

void LayoutItem::set_layout_data(void* data) { layout_data_ = data; }

void LayoutItem::align_in_frame(gfx::Rect frame) {
  gfx::Size limit = max_size();
  layout::Alignment aligned = alignment();

  if (has_height_for_width()) {
    // The item has height for width, so we do the horizontal aligned
    // ourselves and restrict the height max constraint respectively.
    if (limit.w < frame.width() &&
        aligned.horizontal != layout::HorizontalAlignment::use_full_width) {
      frame.x0 += std::trunc((frame.width() - limit.w) *
                             LayoutUtils::relative_horizontal(aligned));
      frame.x1 = frame.x0 + limit.w;
    }
    aligned.horizontal = layout::HorizontalAlignment::use_full_width;

    float min_height = 0;
    get_height_for_width(frame.width(), &min_height, nullptr, nullptr);

    frame.y1 = frame.y0 + std::max(frame.height(), min_height);
    limit.h = min_height;
  }

  set_frame(LayoutUtils::align_in_frame(frame, limit, aligned));
}

void LayoutItem::set_layout(Layout* layout) {
  if (layout == layout_) {
    return;
  }

  Layout* old_layout = layout_;
  layout_ = layout;

  if (old_layout != nullptr) {
    detached_from_layout(old_layout);
  }

  if (View* target = view()) {
    if ((old_layout != nullptr) && (layout_ == nullptr)) {
      target->deregister_layout_item(this);
    } else if ((layout_ != nullptr) && (old_layout == nullptr)) {
      target->register_layout_item(this);
    }
  }

  if (layout_ != nullptr) {
    attached_to_layout();
  }
}

void LayoutItem::layout_invalidated(bool /* children*/) {
  // hook method
}

void LayoutItem::attached_to_layout() {
  // hook method
}

void LayoutItem::detached_from_layout(Layout* /* old_layout*/) {
  // hook method
}

void LayoutItem::ancestor_visibility_changed(bool /* shown*/) {
  // hook method
}

}  // namespace ngui::layout
