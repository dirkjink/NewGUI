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

// Haiku's kVMargin: the space between the menu field's frame and its bar,
// found by experimenting on BeOS R5.
inline constexpr float menu_field_margin = 2.0F;

class MenuFieldBar : public widgets::MenuBar {
 public:
  MenuFieldBar(gfx::Rect frame, bool fixed_size,
               widgets::MenuField* menu_field);
  explicit MenuFieldBar(widgets::MenuField* menu_field);

  void attached_to_window() override;
  void draw(look::DrawContext& context) override;
  void mouse_down(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  void frame_resized(float width, float height) override;
  void make_focus(bool focused = true) override;
  void set_max_content_width(float width) override;
  // part of its menu field, which is the accessible node
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  void set_enabled(bool enabled) override;

  void toggle_pop_up_marker(bool show) { show_pop_up_marker_ = show; }
  [[nodiscard]] bool is_pop_up_marker_shown() const {
    return show_pop_up_marker_;
  }

  gfx::Size min_size() override;
  gfx::Size max_size() override;
  // the menu bar's, or the look's height of the menu field without
  // its margin (ControlLook::control_height(), 18.13)
  void get_preferred_size(float* width, float* height) override;

 private:
  // a field's bar shows its one item, never "»"
  void items_laid_out() override;

  void init();

  widgets::MenuField* menu_field_;
  bool fixed_size_;
  bool show_pop_up_marker_ = true;
  bool is_inside_ = false;
};

}  // namespace ngui::widgets::details
