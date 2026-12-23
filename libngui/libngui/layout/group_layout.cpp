/*
 * Copyright 2010 Haiku, Inc. All rights reserved.
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/GroupLayout.cpp (commit b1d497bb69),
 * without archiving. NewGUI: the weights are kept in a list of the layout
 * instead of layout data allocated per item; the spacing is resolved when it
 * is used; the column and row constraints start with defaults, so that a
 * group whose items are all hidden reports defined values (Haiku left them
 * uninitialized); the minimum of a cell is 0 pixels (Haiku: -1).
 */

#include <libngui/layout/group_layout.hpp>

#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/spacing.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace ngui::layout {

GroupLayout::GroupLayout(layout::Orientation orientation, float spacing)
    : orientation_(orientation) {
  h_spacing_ = details::normalized_spacing(spacing, 0.0F);
  v_spacing_ = h_spacing_;
}

float GroupLayout::spacing() const {
  return LayoutUtils::compose_spacing(h_spacing_);
}

void GroupLayout::set_spacing(float spacing) {
  spacing = details::normalized_spacing(spacing, h_spacing_);
  if (spacing != h_spacing_) {
    h_spacing_ = spacing;
    v_spacing_ = spacing;
    invalidate_layout();
  }
}

layout::Orientation GroupLayout::orientation() const { return orientation_; }

void GroupLayout::set_orientation(layout::Orientation orientation) {
  if (orientation != orientation_) {
    orientation_ = orientation;

    invalidate_layout();
  }
}

float GroupLayout::item_weight(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return 0;
  }

  return weight(item_at(index));
}

void GroupLayout::set_item_weight(std::int32_t index, float weight) {
  if (index < 0 || index >= count_items()) {
    return;
  }

  LayoutItem* item = item_at(index);
  for (auto& entry : weights_) {
    if (entry.first == item) {
      entry.second = weight;
    }
  }

  invalidate_layout();
}

LayoutItem* GroupLayout::add_view(std::unique_ptr<View> child, float weight) {
  return add_view(count_items(), std::move(child), weight);
}

LayoutItem* GroupLayout::add_view(std::int32_t index,
                                  std::unique_ptr<View> child, float weight) {
  LayoutItem* item = add_view(index, std::move(child));
  if (item != nullptr) {
    set_item_weight(index_of_item(item), weight);
  }

  return item;
}

LayoutItem* GroupLayout::add_item(std::unique_ptr<LayoutItem> item,
                                  float weight) {
  return add_item(count_items(), std::move(item), weight);
}

LayoutItem* GroupLayout::add_item(std::int32_t index,
                                  std::unique_ptr<LayoutItem> item,
                                  float weight) {
  LayoutItem* added = add_item(index, std::move(item));
  if (added != nullptr) {
    set_item_weight(index_of_item(added), weight);
  }

  return added;
}

bool GroupLayout::item_added(LayoutItem* item, std::int32_t /* at_index*/) {
  weights_.emplace_back(item, 1.0F);
  return true;
}

void GroupLayout::item_removed(LayoutItem* item, std::int32_t /* from_index*/) {
  std::erase_if(weights_,
                [item](const auto& entry) { return entry.first == item; });
}

void GroupLayout::prepare_items(layout::Orientation /* orientation*/) {
  // filter the visible items
  visible_items_.clear();
  const std::int32_t item_count = count_items();
  for (int i = 0; i < item_count; i++) {
    LayoutItem* item = item_at(i);
    if (item->is_visible()) {
      visible_items_.push_back(item);
    }
  }
}

std::int32_t GroupLayout::internal_count_columns() {
  return (orientation_ == layout::Orientation::horizontal
              ? static_cast<std::int32_t>(visible_items_.size())
              : 1);
}

std::int32_t GroupLayout::internal_count_rows() {
  return (orientation_ == layout::Orientation::vertical
              ? static_cast<std::int32_t>(visible_items_.size())
              : 1);
}

void GroupLayout::get_column_row_constraints(
    layout::Orientation /* orientation*/, std::int32_t index,
    ColumnRowConstraints* constraints) {
  constraints->min = 0;
  constraints->max = size_unlimited;
  constraints->weight = 1;
  if (index >= 0 && std::cmp_less(index, visible_items_.size())) {
    constraints->weight =
        weight(visible_items_[static_cast<std::size_t>(index)]);
  }
}

void GroupLayout::get_item_dimensions(LayoutItem* item,
                                      Dimensions* dimensions) {
  const auto found = std::ranges::find(visible_items_, item);
  if (found == visible_items_.end()) {
    return;
  }
  const std::int32_t index =
      static_cast<std::int32_t>(found - visible_items_.begin());

  if (orientation_ == layout::Orientation::horizontal) {
    dimensions->x = index;
    dimensions->y = 0;
    dimensions->width = 1;
    dimensions->height = 1;
  } else {
    dimensions->x = 0;
    dimensions->y = index;
    dimensions->width = 1;
    dimensions->height = 1;
  }
}

float GroupLayout::weight(LayoutItem* item) const {
  for (const auto& entry : weights_) {
    if (entry.first == item) {
      return entry.second;
    }
  }
  return 0;
}

}  // namespace ngui::layout
