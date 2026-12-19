/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SpaceLayoutItem: empty space in a layout, as glue or struts.

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>

#include <memory>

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
  /// \param min_size The minimum size, in pixels; spacing constants allowed.
  /// \param max_size The maximum size, in pixels (size_unlimited for no limit);
  /// spacing constants allowed.
  /// \param preferred_size The preferred size, in pixels; spacing constants
  /// allowed.
  /// \param alignment How the layout aligns it.
  SpaceLayoutItem(gfx::Size min_size, gfx::Size max_size,
                  gfx::Size preferred_size, layout::Alignment alignment);

  /// Space from 0 to unlimited in both directions.
  /// \return The new item, owned by the caller: minimum and preferred size 0,
  /// maximum size_unlimited, centered.
  [[nodiscard]] static std::unique_ptr<SpaceLayoutItem> create_glue();
  /// Exactly \a width wide (or a spacing constant), any height.
  /// \param width The width, in pixels, or a spacing constant such as
  /// use_default_spacing.
  /// \return The new item, owned by the caller: minimum and preferred height 0,
  /// maximum height size_unlimited.
  [[nodiscard]] static std::unique_ptr<SpaceLayoutItem> create_horizontal_strut(
      float width);
  /// Exactly \a height high (or a spacing constant), any width.
  /// \param height The height, in pixels, or a spacing constant such as
  /// use_default_spacing.
  /// \return The new item, owned by the caller: minimum and preferred width 0,
  /// maximum width size_unlimited.
  [[nodiscard]] static std::unique_ptr<SpaceLayoutItem> create_vertical_strut(
      float height);

  /// The minimum given.
  /// \return The minimum size, in pixels, spacing constants resolved.
  gfx::Size min_size() override;
  /// The maximum given.
  /// \return The maximum size, in pixels, spacing constants resolved.
  gfx::Size max_size() override;
  /// The preferred size given.
  /// \return The preferred size, in pixels, spacing constants resolved.
  gfx::Size preferred_size() override;
  /// The alignment given.
  /// \return The alignment.
  layout::Alignment alignment() override;

  /// Overrides the minimum given to the constructor, and invalidates the
  /// layout if it changed.
  /// \param size The explicit minimum, in pixels; an unset width or height
  /// (size_unset) takes the one given to the constructor again.
  void set_explicit_min_size(gfx::Size size) override;
  /// Overrides the maximum given to the constructor, and invalidates the
  /// layout if it changed.
  /// \param size The explicit maximum, in pixels; an unset width or height
  /// (size_unset) takes the one given to the constructor again.
  void set_explicit_max_size(gfx::Size size) override;
  /// Overrides the preferred size given to the constructor, and invalidates
  /// the layout if it changed.
  /// \param size The explicit preferred size, in pixels; an unset width or
  /// height (size_unset) takes the one given to the constructor again.
  void set_explicit_preferred_size(gfx::Size size) override;
  /// Overrides the alignment given to the constructor, and invalidates the
  /// layout if it changed.
  /// \param alignment The explicit alignment; an unset horizontal or vertical
  /// part takes the one given to the constructor again.
  void set_explicit_alignment(layout::Alignment alignment) override;

  /// Whether it takes space.
  /// \return true if it takes space (the default), false if it was hidden.
  bool is_visible() override;
  /// Makes it take space or not, and invalidates the layout if that changed.
  /// \param visible Whether it takes space.
  void set_visible(bool visible) override;

  /// Where the layout put it.
  /// \return The frame last set by the layout, in the target view's
  /// coordinates; empty at 0, 0 before the first layout.
  gfx::Rect frame() override;
  /// Records the frame.
  /// \param frame The new frame, in the target view's coordinates.
  void set_frame(gfx::Rect frame) override;

 private:
  gfx::Rect frame_ = {0, 0, 0, 0};

  // The next four: as given to the constructor.
  gfx::Size min_size_;
  gfx::Size max_size_;
  gfx::Size preferred_size_;
  layout::Alignment alignment_;

  // The next four: the explicit ones, which go before those of the
  // constructor; their unset parts are taken from those.
  gfx::Size explicit_min_size_ = unset_size;
  gfx::Size explicit_max_size_ = unset_size;
  gfx::Size explicit_preferred_size_ = unset_size;
  layout::Alignment explicit_alignment_;
  bool visible_ = true;
};

}  // namespace ngui::layout
