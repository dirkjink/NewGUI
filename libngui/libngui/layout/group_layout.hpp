/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief GroupLayout: places its items in a row or a column.

#include <memory>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/layout/two_dimensional_layout.hpp>

namespace ngui::layout {

/// Places its items in a row or a column (Haiku's BGroupLayout), each with a
/// weight for the space beyond the preferred sizes. The spacing between items
/// is the look's item spacing by default.
///
/// NewGUI: weights are kept by the layout (Haiku: in the items' layout data);
/// add_view() and add_item() take ownership as in Layout.
class LIBNGUI_EXPORT GroupLayout : public TwoDimensionalLayout {
 public:
  /// A row (Horizontal) or a column (Vertical).
  GroupLayout(layout::Orientation orientation,
              float spacing = use_default_spacing);

  /// The spacing between items, constants resolved.
  [[nodiscard]] float spacing() const;
  /// Sets the spacing (pixels or a spacing constant); NaN counts as 0.
  void set_spacing(float spacing);

  /// Row or column.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Makes it a row or a column.
  void set_orientation(layout::Orientation orientation);

  /// The weight of item \a index; 0 if there is none.
  [[nodiscard]] float item_weight(std::int32_t index) const;
  /// Sets the weight of item \a index, 0 or more; the layout counts negative
  /// weights and NaN as 0 and infinity as the largest float.
  void set_item_weight(std::int32_t index, float weight);

  using Layout::add_item;
  using Layout::add_view;

  /// add_view() with \a weight.
  LayoutItem* add_view(std::unique_ptr<View> child, float weight);
  /// add_view() at \a index with \a weight.
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<View> child,
                       float weight);
  /// add_item() with \a weight.
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item, float weight);
  /// add_item() at \a index with \a weight.
  LayoutItem* add_item(std::int32_t index, std::unique_ptr<LayoutItem> item,
                       float weight);

 protected:
  /// Gives the item the weight 1.
  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  /// Drops the item's weight.
  void item_removed(LayoutItem* item, std::int32_t from_index) override;

  /// Collects the visible items.
  void prepare_items(layout::Orientation orientation) override;

  /// The visible items in a row, else 1.
  std::int32_t internal_count_columns() override;
  /// The visible items in a column, else 1.
  std::int32_t internal_count_rows() override;
  /// The weight of the visible item \a index, no limits.
  void get_column_row_constraints(layout::Orientation orientation,
                                  std::int32_t index,
                                  ColumnRowConstraints* constraints) override;
  /// The cell of a visible item.
  void get_item_dimensions(LayoutItem* item, Dimensions* dimensions) override;

 private:
  float weight(LayoutItem* item) const;

  layout::Orientation orientation_;
  std::vector<std::pair<LayoutItem*, float>> weights_;
  std::vector<LayoutItem*> visible_items_;
};

}  // namespace ngui::layout
