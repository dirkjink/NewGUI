/*
 * Copyright 2006-2010, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>

#include <libngui/export.hpp>
#include <libngui/layout/layout_item.hpp>

namespace ngui::layout {

/*! Empty space in a layout (Haiku's BSpaceLayoutItem): glue that grows,
    struts of a fixed width or height, or any sizes.

    NewGUI: sizes are pixel counts; spacing constants (use_default_spacing
    ...) are resolved by LayoutUtils::compose_spacing() whenever the sizes
    are asked for. */
class LIBNGUI_EXPORT SpaceLayoutItem : public LayoutItem {
 public:
  SpaceLayoutItem(gfx::Size min_size, gfx::Size max_size,
                  gfx::Size preferred_size, layout::Alignment alignment);
  /*!< A space with these sizes and alignment. */
  ~SpaceLayoutItem() override;
  /*!< Destroys the item. */

  static std::unique_ptr<SpaceLayoutItem> create_glue();
  /*!< Space from 0 to unlimited in both directions. */
  static std::unique_ptr<SpaceLayoutItem> create_horizontal_strut(float width);
  /*!< Exactly \a width wide (or a spacing constant),
       any height. */
  static std::unique_ptr<SpaceLayoutItem> create_vertical_strut(float height);
  /*!< Exactly \a height high (or a spacing constant),
       any width. */

  gfx::Size min_size() override;
  /*!< The minimum given. */
  gfx::Size max_size() override;
  /*!< The maximum given. */
  gfx::Size preferred_size() override;
  /*!< The preferred size given. */
  layout::Alignment alignment() override;
  /*!< The alignment given. */

  void set_explicit_min_size(gfx::Size size) override;
  /*!< Replaces the set parts of the minimum. */
  void set_explicit_max_size(gfx::Size size) override;
  /*!< Replaces the set parts of the maximum. */
  void set_explicit_preferred_size(gfx::Size size) override;
  /*!< Replaces the set parts of the preferred size. */
  void set_explicit_alignment(layout::Alignment alignment) override;
  /*!< Replaces the set parts of the alignment. */

  bool is_visible() override;
  /*!< Whether it takes space. */
  void set_visible(bool visible) override;
  /*!< Makes it take space or not. */

  gfx::Rect frame() override;
  /*!< Where the layout put it. */
  void set_frame(gfx::Rect frame) override;
  /*!< Records the frame. */

 private:
  gfx::Rect frame_ = {0, 0, 0, 0};
  gfx::Size min_size_;
  gfx::Size max_size_;
  gfx::Size preferred_size_;
  layout::Alignment alignment_;
  bool visible_ = true;
};

}  // namespace ngui::layout
