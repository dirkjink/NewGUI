/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief GridLayout: places its items in the cells of a grid.

#include <memory>
#include <utility>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/layout/two_dimensional_layout.hpp>

namespace ngui::layout {

/// Places its items in the cells of a grid (Haiku's BGridLayout); an item may
/// span several columns and rows. Columns and rows have weights and may have a
/// minimum and maximum size; columns and rows without items take no space. The
/// grid grows with the items, up to 1024 columns and rows.
///
/// NewGUI: ItemAt(column, row) gives the item that covers the cell, also for
/// the cells after the first of a spanning item (Haiku gave a placeholder
/// pointer there); weights and limits of columns and rows invalidate the layout
/// when they are set.
class LIBNGUI_EXPORT GridLayout : public TwoDimensionalLayout {
 public:
  /// A grid with these spacings between columns and rows.
  GridLayout(float horizontal = use_default_spacing,
             float vertical = use_default_spacing);

  /// The columns of the grid.
  [[nodiscard]] std::int32_t count_columns() const;
  /// The rows of the grid.
  [[nodiscard]] std::int32_t count_rows() const;

  /// The spacing between columns, constants resolved.
  [[nodiscard]] float horizontal_spacing() const;
  /// The spacing between rows, constants resolved.
  [[nodiscard]] float vertical_spacing() const;
  /// Sets the spacing between columns: pixels or a spacing constant; NaN counts
  /// as 0.
  void set_horizontal_spacing(float spacing);
  /// Sets the spacing between rows, as set_horizontal_spacing().
  void set_vertical_spacing(float spacing);
  /// Sets both spacings.
  void set_spacing(float horizontal, float vertical);

  /// Share of extra width (1 by default).
  [[nodiscard]] float column_weight(std::int32_t column) const;
  /// Sets the weight of \a column, 0 or more; the layout counts negative
  /// weights and NaN as 0 and infinity as the largest float.
  void set_column_weight(std::int32_t column, float weight);
  /// size_unset if not set.
  [[nodiscard]] float min_column_width(std::int32_t column) const;
  /// Sets the minimum width of \a column.
  void set_min_column_width(std::int32_t column, float width);
  /// size_unset if not set.
  [[nodiscard]] float max_column_width(std::int32_t column) const;
  /// Sets the maximum width of \a column.
  void set_max_column_width(std::int32_t column, float width);

  /// Share of extra height (1 by default).
  [[nodiscard]] float row_weight(std::int32_t row) const;
  /// Sets the weight of \a row, as set_column_weight().
  void set_row_weight(std::int32_t row, float weight);
  /// size_unset if not set.
  [[nodiscard]] float min_row_height(std::int32_t row) const;
  /// Sets the minimum height of \a row.
  void set_min_row_height(std::int32_t row, float height);
  /// size_unset if not set.
  [[nodiscard]] float max_row_height(std::int32_t row) const;
  /// Sets the maximum height of \a row.
  void set_max_row_height(std::int32_t row, float height);

  using Layout::item_at;
  /// The item covering the cell, or nullptr.
  [[nodiscard]] LayoutItem* item_at(std::int32_t column,
                                    std::int32_t row) const;

  using Layout::add_item;
  using Layout::add_view;

  /// Adds \a child covering these cells; nullptr if a cell is taken or out of
  /// range.
  LayoutItem* add_view(std::unique_ptr<View> child, std::int32_t column,
                       std::int32_t row, std::int32_t column_count = 1,
                       std::int32_t row_count = 1);
  /// The same for a child of the target view.
  LayoutItem* add_view(View* child, std::int32_t column, std::int32_t row,
                       std::int32_t column_count = 1,
                       std::int32_t row_count = 1);
  /// Adds \a item in the first free cell (row by row), in a new column if there
  /// is none; \a index is ignored, as in Haiku.
  LayoutItem* add_item(std::int32_t index,
                       std::unique_ptr<LayoutItem> item) override;
  /// Adds \a item covering these cells; nullptr if a cell is taken or out of
  /// range.
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item, std::int32_t column,
                       std::int32_t row, std::int32_t column_count = 1,
                       std::int32_t row_count = 1);

 protected:
  /// Gives the item one cell at (0, 0) until placed.
  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  /// Frees its cells and shrinks the grid.
  void item_removed(LayoutItem* item, std::int32_t from_index) override;

  /// Whether an item spans columns.
  bool has_multi_column_items() override;
  /// Whether an item spans rows.
  bool has_multi_row_items() override;

  /// count_columns().
  std::int32_t internal_count_columns() override;
  /// count_rows().
  std::int32_t internal_count_rows() override;
  /// Weight and limits of the column or row.
  void get_column_row_constraints(layout::Orientation orientation,
                                  std::int32_t index,
                                  ColumnRowConstraints* constraints) override;
  /// The cells of \a item.
  void get_item_dimensions(LayoutItem* item, Dimensions* dimensions) override;

 private:
  /// Weight and limits of a column or row.
  struct Info {
    float weight = 1;
    float min_size = size_unset;
    float max_size = size_unset;
  };

  bool is_grid_cell_empty(std::int32_t column, std::int32_t row);
  bool are_grid_cells_empty(std::int32_t column, std::int32_t row,
                            std::int32_t column_count, std::int32_t row_count);
  bool insert_item_into_grid(LayoutItem* item);
  void resize_grid(std::int32_t column_count, std::int32_t row_count);
  Dimensions* dimensions_of(LayoutItem* item);
  static const Info* info_at(const std::vector<Info>& infos,
                             std::int32_t index);
  static Info* info_at(std::vector<Info>& infos, std::int32_t index,
                       bool resize);

  std::vector<std::vector<LayoutItem*>> grid_;
  // [column][row]: the item covering the cell
  std::int32_t column_count_ = 0;
  std::int32_t row_count_ = 0;
  std::vector<Info> row_infos_;
  std::vector<Info> column_infos_;
  std::vector<std::pair<LayoutItem*, Dimensions>> dimensions_;
  std::int32_t multi_column_items_ = 0;
  std::int32_t multi_row_items_ = 0;
};

}  // namespace ngui::layout
