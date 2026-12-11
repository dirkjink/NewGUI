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

#include <algorithm>
#include <utility>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

GroupLayout::GroupLayout(BOrientation orientation, float spacing)
    : TwoDimensionalLayout(), orientation_(orientation) {
  h_spacing_ = spacing;
  v_spacing_ = spacing;
}

GroupLayout::~GroupLayout() {}

float GroupLayout::spacing() const {
  return LayoutUtils::compose_spacing(h_spacing_);
}

void GroupLayout::set_spacing(float spacing) {
  if (spacing != h_spacing_) {
    h_spacing_ = spacing;
    v_spacing_ = spacing;
    invalidate_layout();
  }
}

BOrientation GroupLayout::orientation() const { return orientation_; }

void GroupLayout::set_orientation(BOrientation orientation) {
  if (orientation != orientation_) {
    orientation_ = orientation;

    invalidate_layout();
  }
}

float GroupLayout::item_weight(int32 index) const {
  if (index < 0 || index >= count_items()) {
    return 0;
  }

  return weight(item_at(index));
}

void GroupLayout::set_item_weight(int32 index, float weight) {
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

LayoutItem* GroupLayout::add_view(std::unique_ptr<BView> child, float weight) {
  return add_view(-1, std::move(child), weight);
}

LayoutItem* GroupLayout::add_view(int32 index, std::unique_ptr<BView> child,
                                  float weight) {
  LayoutItem* item = add_view(index, std::move(child));
  if (item != nullptr) {
    set_item_weight(index_of_item(item), weight);
  }

  return item;
}

LayoutItem* GroupLayout::add_item(std::unique_ptr<LayoutItem> item,
                                  float weight) {
  return add_item(-1, std::move(item), weight);
}

LayoutItem* GroupLayout::add_item(int32 index, std::unique_ptr<LayoutItem> item,
                                  float weight) {
  LayoutItem* added = add_item(index, std::move(item));
  if (added != nullptr) {
    set_item_weight(index_of_item(added), weight);
  }

  return added;
}

bool GroupLayout::item_added(LayoutItem* item, int32 /* at_index*/) {
  weights_.emplace_back(item, 1.0f);
  return true;
}

void GroupLayout::item_removed(LayoutItem* item, int32 /* fromIndex*/) {
  std::erase_if(weights_,
                [item](const auto& entry) { return entry.first == item; });
}

void GroupLayout::prepare_items(BOrientation /* orientation*/) {
  // filter the visible items
  visible_items_.clear();
  int32 item_count = count_items();
  for (int i = 0; i < item_count; i++) {
    LayoutItem* item = item_at(i);
    if (item->is_visible()) {
      visible_items_.push_back(item);
    }
  }
}

int32 GroupLayout::internal_count_columns() {
  return (orientation_ == BOrientation::Horizontal
              ? (int32)visible_items_.size()
              : 1);
}

int32 GroupLayout::internal_count_rows() {
  return (orientation_ == BOrientation::Vertical ? (int32)visible_items_.size()
                                                 : 1);
}

void GroupLayout::get_column_row_constraints(
    BOrientation /* orientation*/, int32 index,
    ColumnRowConstraints* constraints) {
  constraints->min = 0;
  constraints->max = size_unlimited;
  constraints->weight = 1;
  if (index >= 0 && index < (int32)visible_items_.size()) {
    constraints->weight = weight(visible_items_[(std::size_t)index]);
  }
}

void GroupLayout::get_item_dimensions(LayoutItem* item,
                                      Dimensions* dimensions) {
  const auto found =
      std::find(visible_items_.begin(), visible_items_.end(), item);
  if (found == visible_items_.end()) {
    return;
  }
  int32 index = (int32)(found - visible_items_.begin());

  if (orientation_ == BOrientation::Horizontal) {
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
