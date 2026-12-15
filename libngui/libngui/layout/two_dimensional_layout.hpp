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
  void set_insets(float left, float top, float right, float bottom);
  /// The same left and right, top and bottom.
  void set_insets(float horizontal, float vertical);
  /// The same on all sides.
  void set_insets(float insets);
  /// The insets, spacing constants resolved; each pointer may be nullptr.
  void get_insets(float* left, float* top, float* right, float* bottom) const;

  /// Lays out its columns (Horizontal) or rows (Vertical) together with \a
  /// other's, so that they line up, also across views.
  void align_layout_with(TwoDimensionalLayout* other,
                         layout::Orientation orientation);

  /// The items' minimums, with spacing and insets.
  gfx::Size base_min_size() override;
  /// The items' maximums, with spacing and insets.
  gfx::Size base_max_size() override;
  /// The items' preferred sizes, with spacing and insets.
  gfx::Size base_preferred_size() override;
  /// Full width and height.
  layout::Alignment base_alignment() override;
  /// Whether an item has height for width.
  bool has_height_for_width() override;
  /// The heights for \a width.
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;
  /// Places the layout.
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
  void layout_invalidated(bool children = false) override;
  /// Lays out columns and rows and places the items.
  void do_layout() override;

  /// \a size with the insets.
  [[nodiscard]] gfx::Size add_insets(gfx::Size size) const;
  /// The heights with the top and bottom insets.
  void add_insets(float* min_height, float* max_height,
                  float* preferred_height) const;
  /// \a size without the insets.
  [[nodiscard]] gfx::Size subtract_insets(gfx::Size size) const;

  /// Before the constraints of \a orientation are asked for.
  virtual void prepare_items(layout::Orientation orientation);
  /// Whether an item spans columns.
  virtual bool has_multi_column_items();
  /// Whether an item spans rows.
  virtual bool has_multi_row_items();

  /// The number of columns.
  virtual std::int32_t internal_count_columns() = 0;
  /// The number of rows.
  virtual std::int32_t internal_count_rows() = 0;
  /// The constraints of column or row \a index.
  virtual void get_column_row_constraints(
      layout::Orientation orientation, std::int32_t index,
      ColumnRowConstraints* constraints) = 0;
  /// The cells \a item covers.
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
