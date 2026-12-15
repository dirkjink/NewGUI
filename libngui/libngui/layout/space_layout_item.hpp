/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SpaceLayoutItem: empty space in a layout, as glue or struts.

#include <memory>

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>

namespace ngui::layout {

/// Empty space in a layout (Haiku's BSpaceLayoutItem): glue that grows, struts
/// of a fixed width or height, or any sizes.
///
/// NewGUI: sizes are pixel counts; spacing constants (use_default_spacing ...)
/// are resolved by LayoutUtils::compose_spacing() whenever the sizes are asked
/// for.
class LIBNGUI_EXPORT SpaceLayoutItem : public LayoutItem {
 public:
  /// A space with these sizes and alignment.
  SpaceLayoutItem(gfx::Size min_size, gfx::Size max_size,
                  gfx::Size preferred_size, layout::Alignment alignment);

  /// Space from 0 to unlimited in both directions.
  static std::unique_ptr<SpaceLayoutItem> create_glue();
  /// Exactly \a width wide (or a spacing constant), any height.
  static std::unique_ptr<SpaceLayoutItem> create_horizontal_strut(float width);
  /// Exactly \a height high (or a spacing constant), any width.
  static std::unique_ptr<SpaceLayoutItem> create_vertical_strut(float height);

  /// The minimum given.
  gfx::Size min_size() override;
  /// The maximum given.
  gfx::Size max_size() override;
  /// The preferred size given.
  gfx::Size preferred_size() override;
  /// The alignment given.
  layout::Alignment alignment() override;

  /// Replaces the set parts of the minimum.
  void set_explicit_min_size(gfx::Size size) override;
  /// Replaces the set parts of the maximum.
  void set_explicit_max_size(gfx::Size size) override;
  /// Replaces the set parts of the preferred size.
  void set_explicit_preferred_size(gfx::Size size) override;
  /// Replaces the set parts of the alignment.
  void set_explicit_alignment(layout::Alignment alignment) override;

  /// Whether it takes space.
  bool is_visible() override;
  /// Makes it take space or not.
  void set_visible(bool visible) override;

  /// Where the layout put it.
  gfx::Rect frame() override;
  /// Records the frame.
  void set_frame(gfx::Rect frame) override;

 private:
  gfx::Rect frame_ = {0, 0, 0, 0};
  gfx::Size min_size_;
  gfx::Size max_size_;
  gfx::Size preferred_size_;
  layout::Alignment alignment_;
  bool visible_ = true;
};

}  // namespace ngui::layout
