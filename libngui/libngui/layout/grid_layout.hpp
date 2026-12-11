/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <utility>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/layout/two_dimensional_layout.hpp>

namespace ngui::layout {

/*! Places its items in the cells of a grid (Haiku's BGridLayout); an item
    may span several columns and rows. Columns and rows have weights and may
    have a minimum and maximum size; columns and rows without items take no
    space. The grid grows with the items, up to 1024 columns and rows.

    NewGUI: ItemAt(column, row) gives the item that covers the cell, also
    for the cells after the first of a spanning item (Haiku gave a
    placeholder pointer there); weights and limits of columns and rows
    invalidate the layout when they are set. */
class NGUI_EXPORT GridLayout : public TwoDimensionalLayout {
 public:
  GridLayout(float horizontal = use_default_spacing,
             float vertical = use_default_spacing);
  /*!< A grid with these spacings between columns and
       rows. */
  ~GridLayout() override;
  /*!< Destroys the layout. */

  int32 count_columns() const;
  /*!< The columns of the grid. */
  int32 count_rows() const;
  /*!< The rows of the grid. */

  float horizontal_spacing() const;
  /*!< The spacing between columns, constants resolved. */
  float vertical_spacing() const;
  /*!< The spacing between rows, constants resolved. */
  void set_horizontal_spacing(float spacing);
  /*!< Sets the spacing between columns: pixels or a
       spacing constant; NaN counts as 0. */
  void set_vertical_spacing(float spacing);
  /*!< Sets the spacing between rows, as
       set_horizontal_spacing(). */
  void set_spacing(float horizontal, float vertical);
  /*!< Sets both spacings. */

  float column_weight(int32 column) const;
  /*!< Share of extra width (1 by default). */
  void set_column_weight(int32 column, float weight);
  /*!< Sets the weight of \a column, 0 or more; the
       layout counts negative weights and NaN as 0 and
       infinity as the largest float. */
  float min_column_width(int32 column) const;
  /*!< size_unset if not set. */
  void set_min_column_width(int32 column, float width);
  /*!< Sets the minimum width of \a column. */
  float max_column_width(int32 column) const;
  /*!< size_unset if not set. */
  void set_max_column_width(int32 column, float width);
  /*!< Sets the maximum width of \a column. */

  float row_weight(int32 row) const;
  /*!< Share of extra height (1 by default). */
  void set_row_weight(int32 row, float weight);
  /*!< Sets the weight of \a row, as set_column_weight(). */
  float min_row_height(int32 row) const;
  /*!< size_unset if not set. */
  void set_min_row_height(int32 row, float height);
  /*!< Sets the minimum height of \a row. */
  float max_row_height(int32 row) const;
  /*!< size_unset if not set. */
  void set_max_row_height(int32 row, float height);
  /*!< Sets the maximum height of \a row. */

  using Layout::item_at;
  LayoutItem* item_at(int32 column, int32 row) const;
  /*!< The item covering the cell, or nullptr. */

  using Layout::add_item;
  using Layout::add_view;

  LayoutItem* add_view(std::unique_ptr<BView> child, int32 column, int32 row,
                       int32 column_count = 1, int32 row_count = 1);
  /*!< Adds \a child covering these cells; nullptr if a
       cell is taken or out of range. */
  LayoutItem* add_view(BView* child, int32 column, int32 row,
                       int32 column_count = 1, int32 row_count = 1);
  /*!< The same for a child of the target view. */
  LayoutItem* add_item(int32 index, std::unique_ptr<LayoutItem> item) override;
  /*!< Adds \a item in the first free cell (row by row),
       in a new column if there is none; \a index is
       ignored, as in Haiku. */
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item, int32 column,
                       int32 row, int32 column_count = 1, int32 row_count = 1);
  /*!< Adds \a item covering these cells; nullptr if a
       cell is taken or out of range. */

 protected:
  bool item_added(LayoutItem* item, int32 at_index) override;
  /*!< Gives the item one cell at (0, 0) until placed. */
  void item_removed(LayoutItem* item, int32 from_index) override;
  /*!< Frees its cells and shrinks the grid. */

  bool has_multi_column_items() override;
  /*!< Whether an item spans columns. */
  bool has_multi_row_items() override;
  /*!< Whether an item spans rows. */

  int32 internal_count_columns() override;
  /*!< count_columns(). */
  int32 internal_count_rows() override;
  /*!< count_rows(). */
  void get_column_row_constraints(BOrientation orientation, int32 index,
                                  ColumnRowConstraints* constraints) override;
  /*!< Weight and limits of the column or row. */
  void get_item_dimensions(LayoutItem* item, Dimensions* dimensions) override;
  /*!< The cells of \a item. */

 private:
  /*! Weight and limits of a column or row. */
  struct Info {
    float weight = 1;
    float min_size = size_unset;
    float max_size = size_unset;
  };

  bool is_grid_cell_empty(int32 column, int32 row);
  bool are_grid_cells_empty(int32 column, int32 row, int32 column_count,
                            int32 row_count);
  bool insert_item_into_grid(LayoutItem* item);
  void resize_grid(int32 column_count, int32 row_count);
  Dimensions* dimensions_of(LayoutItem* item);
  static const Info* info_at(const std::vector<Info>& infos, int32 index);
  static Info* info_at(std::vector<Info>& infos, int32 index, bool resize);

  std::vector<std::vector<LayoutItem*>> grid_;
  // [column][row]: the item covering the cell
  int32 column_count_ = 0;
  int32 row_count_ = 0;
  std::vector<Info> row_infos_;
  std::vector<Info> column_infos_;
  std::vector<std::pair<LayoutItem*, Dimensions>> dimensions_;
  int32 multi_column_items_ = 0;
  int32 multi_row_items_ = 0;
};

}  // namespace ngui::layout
