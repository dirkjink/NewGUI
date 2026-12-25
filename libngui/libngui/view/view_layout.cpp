// SPDX-FileCopyrightText: 2001-2019 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Adrian Oanca <adioanca@cotty.iren.ro>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileContributor: Julian Harnath <julian.harnath@rwth-aachen.de>
// SPDX-FileContributor: Joseph Groover <looncraz@looncraz.net>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/View.cpp (commit
// b1d497bb69), in parts, which the comments below name.

// The part of View that handles the layout of a view: its layout, size limits
// and alignment, and the invalidation and running of layouts. The other parts
// are in view.cpp and the other view_*.cpp files.

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/layout_pass.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace ngui {

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69), the
// layout part, from set_layout() to drop_layout(). NewGUI: the view owns its
// layout (unique_ptr); the layout data are members instead of a
// BView::LayoutData; a top-level view tells its window to lay out before the
// next frame instead of posting B_LAYOUT_WINDOW.

layout::Layout* View::set_layout(std::unique_ptr<layout::Layout> layout) {
  flags_ |= ViewFlag::supports_layout;

  // unset and delete the old layout
  drop_layout();

  layout_ = std::move(layout);

  // NewGUI: adding an item and the last step invalidate the layout;
  // layout_invalidated() is a hook, which may change the children, set
  // another layout or destroy this view, and then nothing is touched
  // afterwards.
  const details::ViewWatch watch(this);
  if (layout_) {
    layout_->set_owner(this);

    // add all children
    details::for_each_child_still_there(watch, children_, [this](View* child) {
      if (layout_) {
        (void)layout_->add_view(child);
      }
    });
    if (watch.destroyed()) {
      return nullptr;
    }
  }

  invalidate_layout();
  if (watch.destroyed()) {
    return nullptr;
  }
  return layout_.get();
}

layout::Layout* View::get_layout() { return layout_.get(); }

const layout::Layout* View::get_layout() const { return layout_.get(); }

gfx::Size View::min_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(
      min_size_, (layout_ ? layout_->min_size() : gfx::Size{width, height}));
}

gfx::Size View::max_size() {
  return layout::LayoutUtils::compose_size(
      max_size_,
      (layout_ ? layout_->max_size()
               : gfx::Size{layout::size_unlimited, layout::size_unlimited}));
}

gfx::Size View::preferred_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(
      preferred_size_,
      (layout_ ? layout_->preferred_size() : gfx::Size{width, height}));
}

layout::Alignment View::layout_alignment() {
  return layout::LayoutUtils::compose_alignment(
      alignment_,
      (layout_ ? layout_->alignment()
               : layout::Alignment{
                     .horizontal = layout::HorizontalAlignment::center,
                     .vertical = layout::VerticalAlignment::middle}));
}

void View::get_preferred_size(float* width, float* height) {
  if (width != nullptr) {
    *width = bounds().width();
  }
  if (height != nullptr) {
    *height = bounds().height();
  }
}

void View::resize_to_preferred() {
  // NewGUI: a view with a layout takes the layout's preferred size within
  // its limits, as Window::resize_to_preferred() (API consistency analysis
  // 2026-12-16T15-02-14, finding 65); Haiku took get_preferred_size(), the
  // current bounds, so nothing changed
  if (layout_ != nullptr) {
    const gfx::Size preferred = preferred_size();
    const gfx::Size min = min_size();
    const gfx::Size max = max_size();
    resize_to(std::max(std::min(preferred.w, max.w), min.w),
              std::max(std::min(preferred.h, max.h), min.h));
    return;
  }

  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  resize_to(width, height);
}

// NewGUI: the explicit values lay out anew only when they change (ADR-140)
void View::set_explicit_min_size(gfx::Size size) {
  if (std::exchange(min_size_, size) != size) {
    invalidate_layout();
  }
}

void View::set_explicit_max_size(gfx::Size size) {
  if (std::exchange(max_size_, size) != size) {
    invalidate_layout();
  }
}

void View::set_explicit_preferred_size(gfx::Size size) {
  if (std::exchange(preferred_size_, size) != size) {
    invalidate_layout();
  }
}

void View::set_explicit_size(gfx::Size size) {
  if (min_size_ == size && max_size_ == size && preferred_size_ == size) {
    return;
  }
  min_size_ = size;
  max_size_ = size;
  preferred_size_ = size;
  invalidate_layout();
}

void View::set_explicit_alignment(layout::Alignment alignment) {
  if (std::exchange(alignment_, alignment) != alignment) {
    invalidate_layout();
  }
}

gfx::Size View::explicit_min_size() const { return min_size_; }

gfx::Size View::explicit_max_size() const { return max_size_; }

gfx::Size View::explicit_preferred_size() const { return preferred_size_; }

layout::Alignment View::explicit_alignment() const { return alignment_; }

bool View::has_height_for_width() {
  return layout_ ? layout_->has_height_for_width() : false;
}

void View::get_height_for_width(float width, float* min, float* max,
                                float* preferred) {
  if (layout_) {
    layout_->get_height_for_width(width, min, max, preferred);
  }
}

void View::invalidate_layout(bool descendants) {
  if (layout_invalidation_disabled_ > 0) {
    return;
  }
  if (!min_max_valid_ || layout_in_progress_) {
    // NewGUI: Haiku lost what a hook changed while the view was laid out
    layout::details::LayoutPass::dropped(*this);
    return;
  }

  layout_valid_ = false;
  min_max_valid_ = false;
  // NewGUI: layout_invalidated() is a hook. It may change the siblings or
  // destroy its view: each child still there when its turn comes hears the
  // invalidation once, those added meanwhile are new and laid out with the
  // next pass anyway, and a view that is gone is not touched afterwards.
  const details::ViewWatch watch(this);
  layout_invalidated(descendants);
  if (watch.destroyed()) {
    return;
  }

  if (descendants) {
    details::for_each_child_still_there(
        watch, children_,
        [descendants](View* child) { child->invalidate_layout(descendants); });
    if (watch.destroyed()) {
      return;
    }
  }

  if (layout_) {
    layout_->invalidate_layout(descendants);
  } else {
    invalidate_parent_layout();
  }
  if (watch.destroyed()) {
    return;
  }

  if (parent_ == nullptr && window_ != nullptr) {
    window_->layout_invalidated();
  }
}

void View::enable_layout_invalidation() {
  if (layout_invalidation_disabled_ > 0) {
    layout_invalidation_disabled_--;
  }
}

void View::disable_layout_invalidation() { layout_invalidation_disabled_++; }

bool View::is_layout_invalidation_disabled() const {
  return layout_invalidation_disabled_ > 0;
}

bool View::is_layout_valid() const { return layout_valid_; }

void View::reset_layout_invalidation() { min_max_valid_ = true; }

layout::LayoutContext* View::layout_context() const { return layout_context_; }

void View::layout(bool force) {
  const details::ViewWatch watch(this);
  layout::details::run_layout_passes(
      force,
      [this](bool forced, layout::LayoutContext* context) {
        layout_tree(forced, context);
      },
      [&watch] { return watch.destroyed(); });
}

void View::relayout() {
  if (layout_valid_ && !layout_in_progress_) {
    needs_relayout_ = true;
    if (layout_) {
      layout_->require_layout();
    }

    // layout() is recursive, that is if the parent view is currently laid
    // out, we don't call layout() on this view, but wait for the parent's
    // layout() to do that for us.
    if ((parent_ == nullptr) || !parent_->layout_in_progress_) {
      layout(false);
    }
  }
}

void View::layout_invalidated(bool /* descendants*/) {}

void View::do_layout() {
  if (layout_) {
    layout_->layout_within_context(false, layout_context());
  }
}

void View::layout_changed() {}

void View::layout_tree(bool force, layout::LayoutContext* context) {
  if (needs_relayout_ || !layout_valid_ || force) {
    layout_valid_ = false;

    if (layout_in_progress_) {
      return;
    }

    layout::LayoutContext* old_context = layout_context_;
    layout_context_ = context;

    // NewGUI: do_layout() and layout_changed() are hooks, and the layout
    // calls the frame hooks of the views it places. One may take this view
    // out of its parent and destroy it: it is not touched afterwards. A
    // view that was taken out and lives on, alone or with the subtree it is
    // in, gets no further hook of this pass, nor do its children: what the
    // pass set in it for its time is put back, and its layout stays
    // invalid, so that the next pass it is part of lays it out.
    const details::ViewWatch watch(this);
    const auto taken_out = [&watch] {
      return watch.left_parent() || watch.left_window();
    };
    layout_in_progress_ = true;
    do_layout();
    if (watch.destroyed()) {
      return;
    }
    layout_in_progress_ = false;
    if (taken_out()) {
      layout_valid_ = false;
      layout_context_ = old_context;
      return;
    }

    layout_valid_ = true;
    min_max_valid_ = true;
    needs_relayout_ = false;

    // layout children. NewGUI: their layout hooks may change the
    // children; each one still there is laid out once, those added
    // meanwhile with the next layout, which adding them asks for
    // (ViewHookTest.ALayoutHookMayChangeTheSiblingsThatFollow)
    details::for_each_child_still_there(
        watch, children_, [force, context, &taken_out](View* child) {
          if (child->hide_level_ <= 0 && !taken_out()) {
            child->layout_tree(force, context);
          }
        });
    if (watch.destroyed()) {
      return;
    }
    if (taken_out()) {
      layout_valid_ = false;
      layout_context_ = old_context;
      return;
    }

    layout_changed();
    if (watch.destroyed()) {
      return;
    }

    layout_context_ = old_context;

    // invalidate the drawn content, if requested
    if (flags_.has(ViewFlag::invalidate_after_layout)) {
      invalidate();
    }
  }
}

void View::invalidate_parent_layout() {
  if (parent_ == nullptr) {
    return;
  }

  layout::Layout* layout = layout_.get();
  layout::Layout* layout_parent =
      (layout != nullptr) ? layout->layout() : nullptr;
  if (layout_parent != nullptr) {
    layout_parent->invalidate_layout();
  } else if (!layout_items_.empty()) {
    // NewGUI: a copy, since the invalidation reaches layout_invalidated() of
    // the views above, a hook that may take this view out, which destroys
    // its items, or destroy it. An item is asked only while it still is
    // one of this view's.
    const details::ViewWatch watch(this);
    const std::vector<layout::LayoutItem*> items = layout_items_;
    for (layout::LayoutItem* item : items) {
      if (watch.left_parent()) {
        return;
      }
      if (std::ranges::find(layout_items_, item) != layout_items_.end()) {
        item->layout()->invalidate_layout();
      }
    }
  } else {
    parent_->invalidate_layout();
  }
}

bool View::will_layout() const {
  if (layout_in_progress_) {
    return false;
  }
  if (needs_relayout_ || !layout_valid_ || !min_max_valid_) {
    return true;
  }
  return false;
}

void View::remove_layout_items_from_layout() {
  // Removes the items from their layouts and destroys them.
  while (!layout_items_.empty()) {
    layout::LayoutItem* item = layout_items_.back();
    const std::unique_ptr<layout::LayoutItem> removed = item->remove_self();
    if (!removed) {
      // not in a layout: cannot be registered, but do not loop
      std::erase(layout_items_, item);
    }
  }
}

void View::register_layout_item(layout::LayoutItem* item) {
  layout_items_.push_back(item);
}

void View::deregister_layout_item(layout::LayoutItem* item) {
  std::erase(layout_items_, item);
}

int View::hide_level() const { return hide_level_; }

void View::drop_layout() {
  if (layout_) {
    // The layout's last invalidation must not reach the view, which may
    // be in its destructor; set_layout() invalidates afterwards anyway.
    disable_layout_invalidation();
    layout_->set_owner(nullptr);
    layout_.reset();
    enable_layout_invalidation();
  }
}

}  // namespace ngui
