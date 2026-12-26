// SPDX-FileCopyrightText: 2010-2011 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2006 Ingo Weinhold <bonefish@cs.tu-berlin.de>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/GridLayout.cpp (commit b1d497bb69),
// without archiving. NewGUI:
// - The grid is a std::vector of columns; every cell an item covers holds
//   the item (Haiku: the first one, the others a placeholder 0x1), so that
//   ItemAt(column, row) never gives a pointer that is no item.
// - The cells of the items and the infos of columns and rows are kept in
//   std::vector (Haiku: layout data per item, BList).
// - Items must cover at least one cell and stay within 1024 columns and
//   rows (Haiku limited only the infos, and grew the grid to any size).
// - Setting a weight or limit of a column or row invalidates the layout.
// - The spacings are resolved when they are used.

#include <libngui/layout/grid_layout.hpp>

#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/spacing.hpp>
#include <libngui/layout/two_dimensional_layout.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace ngui::layout {

namespace {

constexpr std::int32_t max_column_row_count = 1024;

// Returns the column count without the empty columns at the end of the grid.
std::int32_t count_used_columns(
    const std::vector<std::vector<LayoutItem*>>& grid,
    std::int32_t column_count, std::int32_t row_count) {
  bool empty = true;
  for (; column_count > 0; column_count--) {
    for (std::int32_t row = 0; empty && row < row_count; row++) {
      empty &= (grid[static_cast<std::size_t>(column_count) - 1]
                    [static_cast<std::size_t>(row)] == nullptr);
    }

    if (!empty) {
      break;
    }
  }
  return column_count;
}

// Returns the row count without the empty rows at the end of the grid.
std::int32_t count_used_rows(const std::vector<std::vector<LayoutItem*>>& grid,
                             std::int32_t column_count,
                             std::int32_t row_count) {
  bool empty = true;
  for (; row_count > 0; row_count--) {
    for (std::int32_t column = 0; empty && column < column_count; column++) {
      empty &= (grid[static_cast<std::size_t>(column)]
                    [static_cast<std::size_t>(row_count) - 1] == nullptr);
    }

    if (!empty) {
      break;
    }
  }
  return row_count;
}

}  // namespace

GridLayout::GridLayout(float horizontal, float vertical) {
  h_spacing_ = details::normalized_spacing(horizontal, 0.0F);
  v_spacing_ = details::normalized_spacing(vertical, 0.0F);
}

std::int32_t GridLayout::count_columns() const { return column_count_; }

std::int32_t GridLayout::count_rows() const { return row_count_; }

float GridLayout::horizontal_spacing() const {
  return LayoutUtils::compose_spacing(h_spacing_);
}

float GridLayout::vertical_spacing() const {
  return LayoutUtils::compose_spacing(v_spacing_);
}

void GridLayout::set_horizontal_spacing(float spacing) {
  spacing = details::normalized_spacing(spacing, h_spacing_);
  if (spacing != h_spacing_) {
    h_spacing_ = spacing;

    invalidate_layout();
  }
}

void GridLayout::set_vertical_spacing(float spacing) {
  spacing = details::normalized_spacing(spacing, v_spacing_);
  if (spacing != v_spacing_) {
    v_spacing_ = spacing;

    invalidate_layout();
  }
}

void GridLayout::set_spacing(float horizontal, float vertical) {
  horizontal = details::normalized_spacing(horizontal, h_spacing_);
  vertical = details::normalized_spacing(vertical, v_spacing_);
  if (horizontal != h_spacing_ || vertical != v_spacing_) {
    h_spacing_ = horizontal;
    v_spacing_ = vertical;

    invalidate_layout();
  }
}

// NewGUI: a column or row the grid cannot have weighs 0, as an item out of
// range of GroupLayout or SplitView (API consistency analysis
// 2026-12-16T15-02-14, finding 65); one it may get weighs 1 until set (Haiku: 1
// for any)
float GridLayout::weight_of(const std::vector<Info>& infos,
                            std::int32_t index) {
  if (index < 0 || index >= max_column_row_count) {
    return 0;
  }
  const Info* info = info_at(infos, index);
  return (info != nullptr) ? info->weight : 1;
}

float GridLayout::column_weight(std::int32_t column) const {
  return weight_of(column_infos_, column);
}

// NewGUI: the setters lay out anew only for a new value (ADR-140)
void GridLayout::set_column_weight(std::int32_t column, float weight) {
  if (Info* info = info_at(column_infos_, column, true);
      info != nullptr && info->weight != weight) {
    info->weight = weight;
    invalidate_layout();
  }
}

float GridLayout::min_column_width(std::int32_t column) const {
  const Info* info = info_at(column_infos_, column);
  return (info != nullptr) ? info->min_size : size_unset;
}

void GridLayout::set_min_column_width(std::int32_t column, float width) {
  if (Info* info = info_at(column_infos_, column, true);
      info != nullptr && info->min_size != width) {
    info->min_size = width;
    invalidate_layout();
  }
}

float GridLayout::max_column_width(std::int32_t column) const {
  const Info* info = info_at(column_infos_, column);
  return (info != nullptr) ? info->max_size : size_unset;
}

void GridLayout::set_max_column_width(std::int32_t column, float width) {
  if (Info* info = info_at(column_infos_, column, true);
      info != nullptr && info->max_size != width) {
    info->max_size = width;
    invalidate_layout();
  }
}

float GridLayout::row_weight(std::int32_t row) const {
  return weight_of(row_infos_, row);
}

void GridLayout::set_row_weight(std::int32_t row, float weight) {
  if (Info* info = info_at(row_infos_, row, true);
      info != nullptr && info->weight != weight) {
    info->weight = weight;
    invalidate_layout();
  }
}

float GridLayout::min_row_height(std::int32_t row) const {
  const Info* info = info_at(row_infos_, row);
  return (info != nullptr) ? info->min_size : size_unset;
}

void GridLayout::set_min_row_height(std::int32_t row, float height) {
  if (Info* info = info_at(row_infos_, row, true);
      info != nullptr && info->min_size != height) {
    info->min_size = height;
    invalidate_layout();
  }
}

float GridLayout::max_row_height(std::int32_t row) const {
  const Info* info = info_at(row_infos_, row);
  return (info != nullptr) ? info->max_size : size_unset;
}

void GridLayout::set_max_row_height(std::int32_t row, float height) {
  if (Info* info = info_at(row_infos_, row, true);
      info != nullptr && info->max_size != height) {
    info->max_size = height;
    invalidate_layout();
  }
}

LayoutItem* GridLayout::item_at(std::int32_t column, std::int32_t row) {
  if (column < 0 || column >= count_columns() || row < 0 ||
      row >= count_rows()) {
    return nullptr;
  }

  return grid_[static_cast<std::size_t>(column)][static_cast<std::size_t>(row)];
}

const LayoutItem* GridLayout::item_at(std::int32_t column,
                                      std::int32_t row) const {
  if (column < 0 || column >= count_columns() || row < 0 ||
      row >= count_rows()) {
    return nullptr;
  }

  return grid_[static_cast<std::size_t>(column)][static_cast<std::size_t>(row)];
}

LayoutItem* GridLayout::add_view(std::unique_ptr<View> child,
                                 std::int32_t column, std::int32_t row,
                                 std::int32_t column_count,
                                 std::int32_t row_count) {
  if (!child) {
    return nullptr;
  }

  return add_item(item_for_view(std::move(child)), column, row, column_count,
                  row_count);
}

LayoutItem* GridLayout::add_view(View* child, std::int32_t column,
                                 std::int32_t row, std::int32_t column_count,
                                 std::int32_t row_count) {
  if (child == nullptr) {
    return nullptr;
  }

  return add_item(item_for_view(child), column, row, column_count, row_count);
}

LayoutItem* GridLayout::add_item(std::int32_t /* index*/,
                                 std::unique_ptr<LayoutItem> item) {
  // find a free spot
  for (std::int32_t row = 0; row < row_count_; row++) {
    for (std::int32_t column = 0; column < column_count_; column++) {
      if (is_grid_cell_empty(column, row)) {
        return add_item(std::move(item), column, row, 1, 1);
      }
    }
  }

  // no free spot, start a new column
  return add_item(std::move(item), column_count_, 0, 1, 1);
}

LayoutItem* GridLayout::add_item(std::unique_ptr<LayoutItem> item,
                                 std::int32_t column, std::int32_t row,
                                 std::int32_t column_count,
                                 std::int32_t row_count) {
  if (column_count < 1 || row_count < 1 ||
      column > max_column_row_count - column_count ||
      row > max_column_row_count - row_count) {
    return nullptr;
  }
  if (!are_grid_cells_empty(column, row, column_count, row_count)) {
    return nullptr;
  }

  LayoutItem* added =
      TwoDimensionalLayout::add_item(count_items(), std::move(item));
  if (added == nullptr) {
    return nullptr;
  }
  // NewGUI: adding ran hooks, which may have filled these cells
  if (!are_grid_cells_empty(column, row, column_count, row_count)) {
    (void)remove_item(added);
    return nullptr;
  }

  // set item dimensions
  if (Dimensions* dimensions = dimensions_of(added)) {
    dimensions->x = column;
    dimensions->y = row;
    dimensions->width = column_count;
    dimensions->height = row_count;
  }

  if (!insert_item_into_grid(added)) {
    (void)remove_item(added);
    return nullptr;
  }

  // NewGUI: the dimensions are set after Layout::add_item() invalidated
  invalidate_layout();

  return added;
}

bool GridLayout::item_added(LayoutItem* item, std::int32_t /* at_index*/) {
  dimensions_.emplace_back(item, Dimensions());
  return true;
}

void GridLayout::item_removed(LayoutItem* item, std::int32_t /* from_index*/) {
  Dimensions item_dimensions;
  if (const Dimensions* dimensions = dimensions_of(item)) {
    item_dimensions = *dimensions;
  }
  std::erase_if(dimensions_,
                [item](const auto& entry) { return entry.first == item; });

  // NewGUI: only an item that was entered in the grid frees cells
  if (item_at(item_dimensions.x, item_dimensions.y) != item) {
    return;
  }

  // remove the item from the grid
  for (int x = 0; x < item_dimensions.width; x++) {
    for (int y = 0; y < item_dimensions.height; y++) {
      // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
      grid_[static_cast<std::size_t>(item_dimensions.x + x)]
           // A valid index in int.
           // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
           [static_cast<std::size_t>(item_dimensions.y + y)] = nullptr;
    }
  }

  // check whether we can shrink the grid
  if (item_dimensions.x + item_dimensions.width == column_count_ ||
      item_dimensions.y + item_dimensions.height == row_count_) {
    std::int32_t column_count = column_count_;
    std::int32_t row_count = row_count_;

    // check for empty columns
    column_count = count_used_columns(grid_, column_count, row_count);

    // check for empty rows
    row_count = count_used_rows(grid_, column_count, row_count);

    // resize the grid
    if (column_count != column_count_ || row_count != row_count_) {
      resize_grid(column_count, row_count);
    }
  }
}

std::int32_t GridLayout::internal_count_columns() { return column_count_; }

std::int32_t GridLayout::internal_count_rows() { return row_count_; }

void GridLayout::get_column_row_constraints(layout::Orientation orientation,
                                            std::int32_t index,
                                            ColumnRowConstraints* constraints) {
  if (orientation == layout::Orientation::horizontal) {
    constraints->min = min_column_width(index);
    constraints->max = max_column_width(index);
    constraints->weight = column_weight(index);
  } else {
    constraints->min = min_row_height(index);
    constraints->max = max_row_height(index);
    constraints->weight = row_weight(index);
  }
}

void GridLayout::get_item_dimensions(LayoutItem* item, Dimensions* dimensions) {
  if (const Dimensions* item_dimensions = dimensions_of(item)) {
    *dimensions = *item_dimensions;
  }
}

bool GridLayout::is_grid_cell_empty(std::int32_t column, std::int32_t row) {
  if (column < 0 || row < 0) {
    return false;
  }
  if (column >= column_count_ || row >= row_count_) {
    return true;
  }

  return grid_[static_cast<std::size_t>(column)]
              [static_cast<std::size_t>(row)] == nullptr;
}

bool GridLayout::are_grid_cells_empty(std::int32_t column, std::int32_t row,
                                      std::int32_t column_count,
                                      std::int32_t row_count) {
  if (column < 0 || row < 0) {
    return false;
  }
  const std::int32_t to_column = std::min(column + column_count, column_count_);
  const std::int32_t to_row = std::min(row + row_count, row_count_);
  for (std::int32_t x = column; x < to_column; x++) {
    for (std::int32_t y = row; y < to_row; y++) {
      if (grid_[static_cast<std::size_t>(x)][static_cast<std::size_t>(y)] !=
          nullptr) {
        return false;
      }
    }
  }

  return true;
}

bool GridLayout::insert_item_into_grid(LayoutItem* item) {
  const Dimensions* dimensions = dimensions_of(item);
  if (dimensions == nullptr) {
    return false;
  }
  const std::int32_t column = dimensions->x;
  const std::int32_t column_count = dimensions->width;
  const std::int32_t row = dimensions->y;
  const std::int32_t row_count = dimensions->height;

  // resize the grid, if necessary
  const std::int32_t new_column_count =
      std::max(column_count_, column + column_count);
  const std::int32_t new_row_count = std::max(row_count_, row + row_count);
  if (new_column_count > column_count_ || new_row_count > row_count_) {
    resize_grid(new_column_count, new_row_count);
  }

  // enter the item in the grid
  for (std::int32_t x = 0; x < column_count; x++) {
    for (std::int32_t y = 0; y < row_count; y++) {
      // valid indices, so neither is negative
      grid_[static_cast<std::size_t>(column) + static_cast<std::size_t>(x)]
           [static_cast<std::size_t>(row) + static_cast<std::size_t>(y)] = item;
    }
  }

  return true;
}

void GridLayout::resize_grid(std::int32_t column_count,
                             std::int32_t row_count) {
  grid_.resize(static_cast<std::size_t>(column_count));
  for (std::vector<LayoutItem*>& column : grid_) {
    column.resize(static_cast<std::size_t>(row_count), nullptr);
  }
  column_count_ = column_count;
  row_count_ = row_count;
}

TwoDimensionalLayout::Dimensions* GridLayout::dimensions_of(LayoutItem* item) {
  for (auto& entry : dimensions_) {
    if (entry.first == item) {
      return &entry.second;
    }
  }
  return nullptr;
}

const GridLayout::Info* GridLayout::info_at(const std::vector<Info>& infos,
                                            std::int32_t index) {
  if (index < 0 || std::cmp_greater_equal(index, infos.size())) {
    return nullptr;
  }
  return &infos[static_cast<std::size_t>(index)];
}

GridLayout::Info* GridLayout::info_at(std::vector<Info>& infos,
                                      std::int32_t index, bool resize) {
  if (index < 0 || index >= max_column_row_count) {
    return nullptr;
  }

  // resize, if necessary and desired
  if (std::cmp_greater_equal(index, infos.size())) {
    if (!resize) {
      return nullptr;
    }
    infos.resize(static_cast<std::size_t>(index) + 1);
  }

  return &infos[static_cast<std::size_t>(index)];
}

}  // namespace ngui::layout
