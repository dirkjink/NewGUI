/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief TwoDimensionalLayout: the base of the group and grid layouts.

#include <memory>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout.hpp>
#include <libngui/layout/layout_utils.hpp>

namespace ngui::layout {

/// The base of layouts that place their items on a grid, each item covering one
/// or more cells (Haiku's BTwoDimensionalLayout): GroupLayout and GridLayout.
/// Subclasses report the items' cells and the constraints of columns and rows;
/// this class lays out both directions, height for width included.
///
/// Insets and spacings may be spacing constants (use_default_spacing ...); they
/// are kept as given and resolved whenever sizes are computed
/// (LayoutUtils::compose_spacing()). Sizes are pixel counts.
class LIBNGUI_EXPORT TwoDimensionalLayout : public AbstractLayout {
 public:
  TwoDimensionalLayout();
  /// Leaves the layouts it is aligned with.
  ~TwoDimensionalLayout() override;
  TwoDimensionalLayout(const TwoDimensionalLayout&) = delete;
  TwoDimensionalLayout& operator=(const TwoDimensionalLayout&) = delete;
  TwoDimensionalLayout(TwoDimensionalLayout&&) = delete;
  TwoDimensionalLayout& operator=(TwoDimensionalLayout&&) = delete;

  /// Space between the layout area and the items.
  /// \param left The left inset, in pixels, or a spacing constant.
  /// \param top The top inset, in pixels, or a spacing constant.
  /// \param right The right inset, in pixels, or a spacing constant.
  /// \param bottom The bottom inset, in pixels, or a spacing constant.
  void set_insets(float left, float top, float right, float bottom);
  /// The same left and right, top and bottom.
  /// \param horizontal The left and right insets, in pixels, or a spacing
  /// constant.
  /// \param vertical The top and bottom insets, in pixels, or a spacing
  /// constant.
  void set_insets(float horizontal, float vertical);
  /// The same on all sides.
  /// \param insets The inset on every side, in pixels, or a spacing constant.
  void set_insets(float insets);
  /// The insets, spacing constants resolved; each pointer may be nullptr.
  /// \param left Receives the left inset, in pixels; may be nullptr.
  /// \param top Receives the top inset, in pixels; may be nullptr.
  /// \param right Receives the right inset, in pixels; may be nullptr.
  /// \param bottom Receives the bottom inset, in pixels; may be nullptr.
  void get_insets(float* left, float* top, float* right, float* bottom) const;

  /// Lays out its columns (Horizontal) or rows (Vertical) together with
  /// \a other's, so that they line up, also across views.
  /// \param other The layout to line up with, not owned; nullptr or this layout
  /// itself does nothing.
  /// \param orientation Orientation::horizontal to line up the columns,
  /// Orientation::vertical to line up the rows.
  void align_layout_with(TwoDimensionalLayout* other,
                         layout::Orientation orientation);

  /// The items' minimums, with spacing and insets.
  /// \return The minimum size the items need, spacing and insets included, in
  /// pixels.
  gfx::Size base_min_size() override;
  /// The items' maximums, with spacing and insets.
  /// \return The maximum size of the items, spacing and insets included, in
  /// pixels; at most size_unlimited.
  gfx::Size base_max_size() override;
  /// The items' preferred sizes, with spacing and insets.
  /// \return The preferred size of the items, spacing and insets included, in
  /// pixels.
  gfx::Size base_preferred_size() override;
  /// Full width and height.
  /// \return HorizontalAlignment::use_full_width and
  /// VerticalAlignment::use_full_height.
  layout::Alignment base_alignment() override;
  /// Whether an item has height for width.
  /// \return true if an item's height depends on its width, false otherwise.
  bool has_height_for_width() override;
  /// The heights for \a width.
  /// \param width The width to compute the heights for, insets included, in
  /// pixels.
  /// \param min Receives the minimum height, insets included; may be nullptr.
  /// Left alone without height for width.
  /// \param max Receives the maximum height, insets included; may be nullptr.
  /// Left alone without height for width.
  /// \param preferred Receives the preferred height, insets included; may be
  /// nullptr. Left alone without height for width.
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;
  /// Places the layout.
  /// \param frame The new frame, in the coordinates of the layout's target
  /// view.
  void set_frame(gfx::Rect frame) override;

 protected:
  /// Constraints of a column or row; size_unset for none.
  struct ColumnRowConstraints {
    float weight = 1;        ///< Share of extra space.
    float min = size_unset;  ///< Smallest size.
    float max = size_unset;  ///< Largest size.
  };

  /// The cells an item covers.
  struct Dimensions {
    std::int32_t x = 0;       ///< First column.
    std::int32_t y = 0;       ///< First row.
    std::int32_t width = 1;   ///< Number of columns.
    std::int32_t height = 1;  ///< Number of rows.
  };

  /// Drops the computed constraints.
  /// \param children Whether the items of nested layouts are invalidated as
  /// well; not used here.
  void layout_invalidated(bool children = false) override;
  /// Lays out columns and rows and places the items.
  void do_layout() override;

  /// \a size with the insets.
  /// \param size A size without the insets, in pixels.
  /// \return \a size plus the left and right insets in width and the top and
  /// bottom insets in height; at most size_unlimited.
  [[nodiscard]] gfx::Size add_insets(gfx::Size size) const;
  /// The heights with the top and bottom insets.
  /// \param min_height The minimum height to add the top and bottom insets to;
  /// may be nullptr.
  /// \param max_height The maximum height to add them to; may be nullptr.
  /// \param preferred_height The preferred height to add them to; may be
  /// nullptr.
  void add_insets(float* min_height, float* max_height,
                  float* preferred_height) const;
  /// \a size without the insets.
  /// \param size A size with the insets, in pixels.
  /// \return \a size less the insets, each extent at least 0.
  [[nodiscard]] gfx::Size subtract_insets(gfx::Size size) const;

  /// Before the constraints of \a orientation are asked for.
  /// \param orientation Orientation::horizontal before the columns'
  /// constraints, Orientation::vertical before the rows'.
  virtual void prepare_items(layout::Orientation orientation);
  /// Whether an item spans columns.
  /// \return true if an item covers more than one column; false by default.
  virtual bool has_multi_column_items();
  /// Whether an item spans rows.
  /// \return true if an item covers more than one row; false by default.
  virtual bool has_multi_row_items();

  /// The number of columns.
  /// \return The number of columns, at least 0.
  virtual std::int32_t internal_count_columns() = 0;
  /// The number of rows.
  /// \return The number of rows, at least 0.
  virtual std::int32_t internal_count_rows() = 0;
  /// The constraints of column or row \a index.
  /// \param orientation Orientation::horizontal for a column,
  /// Orientation::vertical for a row.
  /// \param index The index of the column or row, from 0.
  /// \param constraints Receives the constraints; not nullptr.
  virtual void get_column_row_constraints(
      layout::Orientation orientation, std::int32_t index,
      ColumnRowConstraints* constraints) = 0;
  /// The cells \a item covers.
  /// \param item One of the layout's items.
  /// \param dimensions Receives the cells \a item covers; not nullptr.
  virtual void get_item_dimensions(LayoutItem* item,
                                   Dimensions* dimensions) = 0;

  float left_inset_ = 0;    ///< As given, maybe a constant.
  float right_inset_ = 0;   ///< As given, maybe a constant.
  float top_inset_ = 0;     ///< As given, maybe a constant.
  float bottom_inset_ = 0;  ///< As given, maybe a constant.
  float h_spacing_ = 0;     ///< As given, maybe a constant.
  float v_spacing_ = 0;     ///< As given, maybe a constant.

 private:
  class CompoundLayouter;
  class LocalLayouter;
  class VerticalCompoundLayouter;

  friend class LocalLayouter;

  void validate_min_max();

  std::unique_ptr<LocalLayouter> local_layouter_;
};

}  // namespace ngui::layout
