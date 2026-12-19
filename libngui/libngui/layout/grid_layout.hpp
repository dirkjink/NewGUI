/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief GridLayout: places its items in the cells of a grid.

#include <libngui/export.hpp>
#include <libngui/layout/two_dimensional_layout.hpp>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace ngui::layout {

/// Places its items in the cells of a grid (Haiku's BGridLayout); an item may
/// span several columns and rows. Columns and rows have weights and may have a
/// minimum and maximum size; columns and rows without items take no space. The
/// grid grows with the items, up to 1024 columns and rows.
///
/// NewGUI: item_at(column, row) gives the item that covers the cell, also for
/// the cells after the first of a spanning item (Haiku gave a placeholder
/// pointer there); weights and limits of columns and rows invalidate the layout
/// when they are set.
class LIBNGUI_EXPORT GridLayout : public TwoDimensionalLayout {
 public:
  /// A grid with these spacings between columns and rows.
  /// \param horizontal The spacing between columns, in logical pixels or a
  /// spacing constant such as use_default_spacing.
  /// \param vertical The spacing between rows, in logical pixels or a spacing
  /// constant.
  explicit GridLayout(float horizontal = use_default_spacing,
                      float vertical = use_default_spacing);

  /// The columns of the grid.
  /// \return The number of columns, up to 1024; 0 for an empty grid.
  [[nodiscard]] std::int32_t count_columns() const;
  /// The rows of the grid.
  /// \return The number of rows, up to 1024; 0 for an empty grid.
  [[nodiscard]] std::int32_t count_rows() const;

  /// The spacing between columns, constants resolved.
  /// \return The spacing between columns, in logical pixels.
  [[nodiscard]] float horizontal_spacing() const;
  /// The spacing between rows, constants resolved.
  /// \return The spacing between rows, in logical pixels.
  [[nodiscard]] float vertical_spacing() const;
  /// Sets the spacing between columns: pixels or a spacing constant; NaN counts
  /// as 0.
  /// \param spacing The new spacing, in logical pixels or a spacing constant
  /// such as use_default_spacing.
  void set_horizontal_spacing(float spacing);
  /// Sets the spacing between rows, as set_horizontal_spacing().
  /// \param spacing The new spacing, in logical pixels or a spacing constant
  /// such as use_default_spacing.
  void set_vertical_spacing(float spacing);
  /// Sets both spacings.
  /// \param horizontal The spacing between columns, as for
  /// set_horizontal_spacing().
  /// \param vertical The spacing between rows, as for set_vertical_spacing().
  void set_spacing(float horizontal, float vertical);

  /// Share of extra width (1 by default).
  /// \param column The column, from 0.
  /// \return The weight of \a column; 1 if none was set; 0 if \a column is out
  /// of range (below 0 or above 1023), as GroupLayout::item_weight() (NewGUI:
  /// Haiku gave 1).
  [[nodiscard]] float column_weight(std::int32_t column) const;
  /// Sets the weight of \a column, 0 or more; the layout counts negative
  /// weights and NaN as 0 and infinity as the largest float.
  /// \param column The column, from 0 to 1023; others are ignored.
  /// \param weight The share of extra width.
  void set_column_weight(std::int32_t column, float weight);
  /// size_unset if not set.
  /// \param column The column, from 0.
  /// \return The minimum width of \a column, in logical pixels; size_unset if
  /// none was set or \a column is out of range.
  [[nodiscard]] float min_column_width(std::int32_t column) const;
  /// Sets the minimum width of \a column.
  /// \param column The column, from 0 to 1023; others are ignored.
  /// \param width The minimum width, in logical pixels; size_unset for none.
  void set_min_column_width(std::int32_t column, float width);
  /// size_unset if not set.
  /// \param column The column, from 0.
  /// \return The maximum width of \a column, in logical pixels; size_unset if
  /// none was set or \a column is out of range.
  [[nodiscard]] float max_column_width(std::int32_t column) const;
  /// Sets the maximum width of \a column.
  /// \param column The column, from 0 to 1023; others are ignored.
  /// \param width The maximum width, in logical pixels; size_unset for none.
  void set_max_column_width(std::int32_t column, float width);

  /// Share of extra height (1 by default).
  /// \param row The row, from 0.
  /// \return The weight of \a row; 1 if none was set; 0 if \a row is out of
  /// range (below 0 or above 1023).
  [[nodiscard]] float row_weight(std::int32_t row) const;
  /// Sets the weight of \a row, as set_column_weight().
  /// \param row The row, from 0 to 1023; others are ignored.
  /// \param weight The share of extra height.
  void set_row_weight(std::int32_t row, float weight);
  /// size_unset if not set.
  /// \param row The row, from 0.
  /// \return The minimum height of \a row, in logical pixels; size_unset if
  /// none was set or \a row is out of range.
  [[nodiscard]] float min_row_height(std::int32_t row) const;
  /// Sets the minimum height of \a row.
  /// \param row The row, from 0 to 1023; others are ignored.
  /// \param height The minimum height, in logical pixels; size_unset for none.
  void set_min_row_height(std::int32_t row, float height);
  /// size_unset if not set.
  /// \param row The row, from 0.
  /// \return The maximum height of \a row, in logical pixels; size_unset if
  /// none was set or \a row is out of range.
  [[nodiscard]] float max_row_height(std::int32_t row) const;
  /// Sets the maximum height of \a row.
  /// \param row The row, from 0 to 1023; others are ignored.
  /// \param height The maximum height, in logical pixels; size_unset for none.
  void set_max_row_height(std::int32_t row, float height);

  using Layout::item_at;
  /// The item covering the cell, or nullptr.
  /// \param column The column of the cell, from 0.
  /// \param row The row of the cell, from 0.
  /// \return The item covering the cell, owned by the layout; nullptr for an
  /// empty cell or one out of range.
  [[nodiscard]] LayoutItem* item_at(std::int32_t column,
                                    std::int32_t row) const;

  using Layout::add_item;
  using Layout::add_view;

  /// Adds \a child covering these cells; nullptr if a cell is taken or out of
  /// range.
  /// \param child The view to add; the layout's target view takes ownership.
  /// \param column The first column it covers, from 0.
  /// \param row The first row it covers, from 0.
  /// \param column_count The number of columns it covers, at least 1.
  /// \param row_count The number of rows it covers, at least 1.
  /// \return The new item, owned by the layout; nullptr if \a child is nullptr,
  /// a cell is taken, the cells reach beyond 1024 columns or rows, or
  /// Layout::add_item() fails for the item.
  LayoutItem* add_view(std::unique_ptr<View> child, std::int32_t column,
                       std::int32_t row, std::int32_t column_count = 1,
                       std::int32_t row_count = 1);
  /// The same for a child of the target view.
  /// \param child A child of the target view; not owned.
  /// \param column The first column it covers, from 0.
  /// \param row The first row it covers, from 0.
  /// \param column_count The number of columns it covers, at least 1.
  /// \param row_count The number of rows it covers, at least 1.
  /// \return The new item, owned by the layout; nullptr if \a child is nullptr,
  /// a cell is taken, the cells reach beyond 1024 columns or rows, or
  /// Layout::add_item() fails for the item.
  LayoutItem* add_view(View* child, std::int32_t column, std::int32_t row,
                       std::int32_t column_count = 1,
                       std::int32_t row_count = 1);
  /// Adds \a item in the first free cell (row by row), in a new column if there
  /// is none; \a index is ignored, as in Haiku.
  /// \param index Ignored.
  /// \param item The item to add; the layout takes ownership.
  /// \return \a item, now owned by the layout; nullptr if Layout::add_item()
  /// fails for it (no target, \a item is nullptr, a layout with an owner, or
  /// refused).
  LayoutItem* add_item(std::int32_t index,
                       std::unique_ptr<LayoutItem> item) override;
  /// Adds \a item covering these cells; nullptr if a cell is taken or out of
  /// range.
  /// \param item The item to add; the layout takes ownership.
  /// \param column The first column it covers, from 0.
  /// \param row The first row it covers, from 0.
  /// \param column_count The number of columns it covers, at least 1.
  /// \param row_count The number of rows it covers, at least 1.
  /// \return \a item, now owned by the layout; nullptr if a cell is taken, the
  /// cells reach beyond 1024 columns or rows, or Layout::add_item() fails for
  /// it.
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item, std::int32_t column,
                       std::int32_t row, std::int32_t column_count = 1,
                       std::int32_t row_count = 1);

 protected:
  /// Gives the item one cell at (0, 0) until placed.
  /// \param item The new item, owned by the layout.
  /// \param at_index Its index in the item list, from 0; ignored.
  /// \return Always true: every item is kept.
  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  /// Frees its cells and shrinks the grid.
  /// \param item The removed item.
  /// \param from_index The index it had in the item list, from 0; ignored.
  void item_removed(LayoutItem* item, std::int32_t from_index) override;

  /// Whether an item spans columns.
  /// \return true if at least one item covers more than one column.
  bool has_multi_column_items() override;
  /// Whether an item spans rows.
  /// \return true if at least one item covers more than one row.
  bool has_multi_row_items() override;

  /// count_columns().
  /// \return The number of columns.
  std::int32_t internal_count_columns() override;
  /// count_rows().
  /// \return The number of rows.
  std::int32_t internal_count_rows() override;
  /// Weight and limits of the column or row.
  /// \param orientation horizontal for a column, vertical for a row.
  /// \param index The column or row, from 0.
  /// \param constraints Receives the weight and the minimum and maximum size;
  /// must not be nullptr.
  void get_column_row_constraints(layout::Orientation orientation,
                                  std::int32_t index,
                                  ColumnRowConstraints* constraints) override;
  /// The cells of \a item.
  /// \param item An item of the layout.
  /// \param dimensions Receives the first column and row and the number of
  /// columns and rows of \a item; unchanged for an item not in the layout.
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
  static float weight_of(const std::vector<Info>& infos, std::int32_t index);

  // [column][row]: the item covering the cell
  std::vector<std::vector<LayoutItem*>> grid_;
  std::int32_t column_count_ = 0;
  std::int32_t row_count_ = 0;
  std::vector<Info> row_infos_;
  std::vector<Info> column_infos_;
  std::vector<std::pair<LayoutItem*, Dimensions>> dimensions_;
  std::int32_t multi_column_items_ = 0;
  std::int32_t multi_row_items_ = 0;
};

}  // namespace ngui::layout
