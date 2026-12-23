/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief GroupLayout: places its items in a row or a column.

#include <libngui/export.hpp>
#include <libngui/layout/two_dimensional_layout.hpp>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace ngui::layout {

/// Places its items in a row or a column (Haiku's BGroupLayout), each with a
/// weight for the space beyond the preferred sizes. The spacing between items
/// is the look's item spacing by default.
///
/// NewGUI: weights are kept by the layout (Haiku: in the items' layout data);
/// what add_view() and add_item() are given is taken over as in Layout.
class LIBNGUI_EXPORT GroupLayout : public TwoDimensionalLayout {
 public:
  /// A row (Orientation::horizontal) or a column (Orientation::vertical).
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between items, in logical pixels or a spacing
  /// constant; the look's item spacing by default.
  explicit GroupLayout(layout::Orientation orientation,
                       float spacing = use_default_spacing);

  /// The spacing between items, constants resolved.
  /// \return The spacing between items, in logical pixels.
  [[nodiscard]] float spacing() const;
  /// Sets the spacing (pixels or a spacing constant). NaN is ignored; pixels
  /// stop at size_unlimited in both directions.
  /// \param spacing The space between items, in logical pixels or a spacing
  /// constant such as use_default_spacing.
  void set_spacing(float spacing);

  /// Row or column.
  /// \return Orientation::horizontal for a row, Orientation::vertical for a
  /// column.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Makes it a row or a column.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  void set_orientation(layout::Orientation orientation);

  /// The weight of item \a index; 0 if there is none.
  /// \param index The item's index, from 0.
  /// \return The weight; 0 for an index out of range.
  [[nodiscard]] float item_weight(std::int32_t index) const;
  /// Sets the weight of item \a index, 0 or more; the layout counts negative
  /// weights and NaN as 0 and infinity as the largest float.
  /// \param index The item's index, from 0; out of range is ignored.
  /// \param weight The item's share of the space beyond the preferred sizes.
  void set_item_weight(std::int32_t index, float weight);

  using Layout::add_item;
  using Layout::add_view;

  /// add_view() with \a weight.
  /// \param child The view to add, taken over by the layout's target view.
  /// \param weight Its share of the space beyond the preferred sizes.
  /// \return The new item, owned by the layout; nullptr if it was not added (as
  /// Layout::add_view()).
  LayoutItem* add_view(std::unique_ptr<View> child, float weight);
  /// add_view() at \a index with \a weight.
  /// \param index Where to insert the item; from 0 to
  /// count_items(); out of range refuses it.
  /// \param child The view to add, taken over by the layout's target view.
  /// \param weight Its share of the space beyond the preferred sizes.
  /// \return The new item, owned by the layout; nullptr if it was not added (as
  /// Layout::add_view()).
  LayoutItem* add_view(std::int32_t index, std::unique_ptr<View> child,
                       float weight);
  /// add_item() with \a weight.
  /// \param item The item to add, taken over by the layout.
  /// \param weight Its share of the space beyond the preferred sizes.
  /// \return The item, owned by the layout; nullptr if it was not added (it is
  /// then destroyed).
  LayoutItem* add_item(std::unique_ptr<LayoutItem> item, float weight);
  /// add_item() at \a index with \a weight.
  /// \param index Where to insert \a item; from 0 to
  /// count_items(); out of range refuses it.
  /// \param item The item to add, taken over by the layout.
  /// \param weight Its share of the space beyond the preferred sizes.
  /// \return The item, owned by the layout; nullptr if it was not added (it is
  /// then destroyed).
  LayoutItem* add_item(std::int32_t index, std::unique_ptr<LayoutItem> item,
                       float weight);

 protected:
  /// Gives the item the weight 1.
  /// \param item The new item, owned by the layout.
  /// \param at_index Its index, from 0.
  /// \return Always true: every item is kept.
  bool item_added(LayoutItem* item, std::int32_t at_index) override;
  /// Drops the item's weight.
  /// \param item The removed item.
  /// \param from_index The index it had, from 0.
  void item_removed(LayoutItem* item, std::int32_t from_index) override;

  /// Collects the visible items.
  /// \param orientation The orientation whose constraints are asked for next;
  /// the visible items are the same for both.
  void prepare_items(layout::Orientation orientation) override;

  /// The visible items in a row, else 1.
  /// \return The number of columns.
  std::int32_t internal_count_columns() override;
  /// The visible items in a column, else 1.
  /// \return The number of rows.
  std::int32_t internal_count_rows() override;
  /// The weight of the visible item \a index, no limits.
  /// \param orientation Whether \a index is a column or a row; unused, the
  /// layout's own orientation decides.
  /// \param index The visible item's index, from 0; out of range gives the
  /// weight 1.
  /// \param constraints Receives the weight, a minimum of 0 and an unlimited
  /// maximum.
  void get_column_row_constraints(layout::Orientation orientation,
                                  std::int32_t index,
                                  ColumnRowConstraints* constraints) override;
  /// The cell of a visible item.
  /// \param item The item asked for; an invisible item leaves \a dimensions
  /// unchanged.
  /// \param dimensions Receives the item's cell: one column and one row.
  void get_item_dimensions(LayoutItem* item, Dimensions* dimensions) override;

 private:
  [[nodiscard]] float weight(LayoutItem* item) const;

  layout::Orientation orientation_;
  std::vector<std::pair<LayoutItem*, float>> weights_;
  std::vector<LayoutItem*> visible_items_;
};

}  // namespace ngui::layout
