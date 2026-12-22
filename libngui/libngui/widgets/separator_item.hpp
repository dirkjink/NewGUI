/*
 * Copyright 2001-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/SeparatorItem.cpp (commit b1d497bb69)
 */
#pragma once

/// \file
/// \brief SeparatorItem: a line between groups of menu items.

#include <libngui/export.hpp>
#include <libngui/widgets/menu_item.hpp>

namespace ngui::widgets {

/// A line between groups of menu items (Haiku's BSeparatorItem); it can never
/// be enabled or chosen.
class LIBNGUI_EXPORT SeparatorItem : public MenuItem {
 public:
  /// A separator.
  SeparatorItem();

  /// Does nothing: a separator stays disabled.
  /// \param enable Ignored.
  void set_enabled(bool enable) override;

 protected:
  /// 2 wide; in a column 0.8 times the font size high (even, at least 4); in a
  /// row 2.
  /// \param width Receives the width in logical pixels; may be nullptr.
  /// \param height Receives the height in logical pixels; may be nullptr.
  void get_content_size(float* width, float* height) override;
  /// An etched line across the middle.
  /// \param context The canvas, look and environment to draw with.
  void draw(look::DrawContext& context) override;
};

}  // namespace ngui::widgets
