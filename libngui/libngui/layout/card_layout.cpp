// SPDX-FileCopyrightText: 2006-2009 Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/CardLayout.cpp (commit b1d497bb69),
// without archiving. NewGUI: get_height_for_width() takes the largest preferred
// height of the items, as validate_min_max() does for the preferred size
// (Haiku took the smallest); an item that is not in the layout is ignored
// by set_visible_item() (Haiku called the debugger).

#include <libngui/layout/card_layout.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

namespace ngui::layout {

CardLayout::CardLayout()
    : min_{0, 0}, max_{size_unlimited, size_unlimited}, preferred_{0, 0} {}

LayoutItem* CardLayout::visible_item() { return visible_item_; }

const LayoutItem* CardLayout::visible_item() const { return visible_item_; }

std::int32_t CardLayout::visible_index() const {
  return index_of_item(visible_item_);
}

void CardLayout::set_visible_item(std::int32_t index) {
  set_visible_item(item_at(index));
}

void CardLayout::set_visible_item(LayoutItem* item) {
  if (item == visible_item_) {
    return;
  }

  if (item != nullptr && index_of_item(item) < 0) {
    return;
  }

  // Changing an item's visibility will invalidate its parent's layout (us),
  // which would normally cause the min-max to be re-computed. But in this
  // case, that is unnecessary, and so we can skip it.
  const bool min_max_valid = min_max_valid_;

  // NewGUI: hiding and showing run layout_invalidated() of the views above, a
  // hook, which may destroy this layout, take the new item out or show another
  // one (ADR-150). The new item counts as the visible one before the first
  // hook, so that item_removed() clears it when it goes.
  const std::weak_ptr<const bool> alive = life_sign();
  LayoutItem* const hidden = std::exchange(visible_item_, item);
  if (hidden != nullptr) {
    hidden->set_visible(false);
    if (alive.expired() || visible_item_ != item) {
      return;
    }
  }

  if (visible_item_ != nullptr) {
    visible_item_->set_visible(true);
    if (alive.expired()) {
      return;
    }
  }

  min_max_valid_ = min_max_valid;
}

gfx::Size CardLayout::base_min_size() {
  validate_min_max();
  return min_;
}

gfx::Size CardLayout::base_max_size() {
  validate_min_max();
  return max_;
}

gfx::Size CardLayout::base_preferred_size() {
  validate_min_max();
  return preferred_;
}

layout::Alignment CardLayout::base_alignment() {
  return {.horizontal = layout::HorizontalAlignment::use_full_width,
          .vertical = layout::VerticalAlignment::use_full_height};
}

bool CardLayout::has_height_for_width() {
  const std::int32_t count = count_items();
  for (std::int32_t i = 0; i < count; i++) {
    if (item_at(i)->has_height_for_width()) {
      return true;
    }
  }

  return false;
}

void CardLayout::get_height_for_width(float width, float* min, float* max,
                                      float* preferred) {
  validate_min_max();

  // init with useful values
  float min_height = min_.h;
  float max_height = max_.h;
  float preferred_height = preferred_.h;

  // apply the items' constraints
  const std::int32_t count = count_items();
  for (std::int32_t i = 0; i < count; i++) {
    LayoutItem* item = item_at(i);
    if (item->has_height_for_width()) {
      float item_min_height = 0.0F;
      float item_max_height = 0.0F;
      float item_preferred_height = 0.0F;
      item->get_height_for_width(width, &item_min_height, &item_max_height,
                                 &item_preferred_height);
      min_height = std::max(min_height, item_min_height);
      max_height = std::min(max_height, item_max_height);
      preferred_height = std::max(preferred_height, item_preferred_height);
    }
  }

  // adjust max and preferred, if necessary
  max_height = std::max(max_height, min_height);
  preferred_height = std::max(preferred_height, min_height);
  preferred_height = std::min(preferred_height, max_height);

  if (min != nullptr) {
    *min = min_height;
  }
  if (max != nullptr) {
    *max = max_height;
  }
  if (preferred != nullptr) {
    *preferred = preferred_height;
  }
}

void CardLayout::layout_invalidated(bool /* children*/) {
  min_max_valid_ = false;
}

void CardLayout::do_layout() {
  validate_min_max();

  const gfx::Rect area = layout_area();
  gfx::Size size = {area.width(), area.height()};

  // this cannot be done when we are viewless, as our children
  // would not get cut off in the right place.
  if (owner() != nullptr) {
    size.w = std::max(size.w, min_.w);
    size.h = std::max(size.h, min_.h);
  }

  if (visible_item_ != nullptr) {
    visible_item_->align_in_frame(
        {area.x0, area.y0, area.x0 + size.w, area.y0 + size.h});
  }
}

bool CardLayout::item_added(LayoutItem* item, std::int32_t /* at_index*/) {
  if (count_items() <= 1) {
    set_visible_item(item);
  } else {
    item->set_visible(false);
  }
  return true;
}

void CardLayout::item_removed(LayoutItem* item, std::int32_t /* from_index*/) {
  min_max_valid_ = false;

  if (visible_item_ == item) {
    LayoutItem* new_visible_item = nullptr;
    set_visible_item(new_visible_item);
  }
}

void CardLayout::validate_min_max() {
  if (min_max_valid_) {
    return;
  }

  min_.w = 0;
  min_.h = 0;
  max_.w = size_unlimited;
  max_.h = size_unlimited;
  preferred_.w = 0;
  preferred_.h = 0;

  const std::int32_t item_count = count_items();
  for (std::int32_t i = 0; i < item_count; i++) {
    LayoutItem* item = item_at(i);

    const gfx::Size min = item->min_size();
    const gfx::Size max = item->max_size();
    const gfx::Size preferred = item->preferred_size();

    min_.w = std::max(min_.w, min.w);
    min_.h = std::max(min_.h, min.h);

    max_.w = std::min(max_.w, max.w);
    max_.h = std::min(max_.h, max.h);

    preferred_.w = std::max(preferred_.w, preferred.w);
    preferred_.h = std::max(preferred_.h, preferred.h);
  }

  max_.w = std::max(max_.w, min_.w);
  max_.h = std::max(max_.h, min_.h);

  preferred_.w = std::max(preferred_.w, min_.w);
  preferred_.h = std::max(preferred_.h, min_.h);
  preferred_.w = std::min(preferred_.w, max_.w);
  preferred_.h = std::min(preferred_.h, max_.h);

  min_max_valid_ = true;
  reset_layout_invalidation();
}

}  // namespace ngui::layout
