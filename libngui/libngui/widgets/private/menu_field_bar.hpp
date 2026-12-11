/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The menu bar inside a MenuField (Haiku's _BMCMenuBar_ in BMCPrivate.h):
// one item, whose submenu is the field's menu. Internal.

#include <libngui/widgets/menu_bar.hpp>

namespace ngui::widgets {
class MenuField;
}  // namespace ngui::widgets

namespace ngui::widgets::details {

// Haiku's kVMargin: the space between the menu field's frame and its bar.
inline constexpr float menu_field_margin = 2.0f;

class MenuFieldBar : public widgets::MenuBar {
 public:
  MenuFieldBar(gfx::Rect frame, bool fixed_size,
               widgets::MenuField* menu_field);
  explicit MenuFieldBar(widgets::MenuField* menu_field);

  void AttachedToWindow() override;
  void Draw(look::DrawContext& context) override;
  void MouseDown(gfx::Point where) override;
  void MouseMoved(gfx::Point where, BMouseTransit transit,
                  const BMessage* drag_message) override;
  void FrameResized(float width, float height) override;
  void MakeFocus(bool focused = true) override;
  void set_max_content_width(float width) override;
  // part of its menu field, which is the accessible node
  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  void set_enabled(bool enabled) override;

  void toggle_pop_up_marker(bool show) { show_pop_up_marker_ = show; }
  bool is_pop_up_marker_shown() const { return show_pop_up_marker_; }

  gfx::Size MinSize() override;
  gfx::Size MaxSize() override;
  // the menu bar's, or the look's height of the menu field without
  // its margin (ControlLook::control_height(), 18.13)
  void GetPreferredSize(float* width, float* height) override;

 private:
  void init();

  widgets::MenuField* menu_field_;
  bool fixed_size_;
  bool show_pop_up_marker_ = true;
  bool is_inside_ = false;
};

}  // namespace ngui::widgets::details
