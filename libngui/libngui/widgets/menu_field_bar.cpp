/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/BMCPrivate.cpp (commit
 * b1d497bb69), _BMCMenuBar_, without archiving. NewGUI:
 * - _BMCFilter_ (a mouse down on the bar goes to the menu field) is
 *   mouse_down().
 * - draw() does not resize the bar (Haiku corrected its width there in
 *   frame mode); MenuField::frame_resized() keeps a fixed bar's width.
 * - frame_resized() invalidates the whole menu field instead of its edges.
 * - No 'TICK' message (no MessageRunner sends it).
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Marc Flerackers, mflerackers@androme.be
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/private/menu_field_bar.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <optional>

namespace ngui::widgets::details {

namespace {

constexpr float pop_up_indicator_width = 13.0F;

}  // namespace

MenuFieldBar::MenuFieldBar(gfx::Rect frame, bool fixed_size,
                           widgets::MenuField* menu_field)
    : widgets::MenuBar(frame, "_mc_mb_", follow_left_top,
                       widgets::MenuLayout::in_row, !fixed_size),
      menu_field_(menu_field),
      fixed_size_(fixed_size) {
  init();
}

MenuFieldBar::MenuFieldBar(widgets::MenuField* menu_field)
    : widgets::MenuBar("_mc_mb_", widgets::MenuLayout::in_row),
      menu_field_(menu_field),
      fixed_size_(true) {
  init();
}

void MenuFieldBar::items_laid_out() {}

void MenuFieldBar::attached_to_window() {
  menu_field_ = dynamic_cast<widgets::MenuField*>(parent());

  // Don't cause the key_menu_bar to change by being attached
  widgets::MenuBar* menu_bar = window()->key_menu_bar();
  widgets::MenuBar::attached_to_window();
  window()->set_key_menu_bar(menu_bar);

  if (fixed_size_ && !flags().has(ViewFlag::supports_layout)) {
    set_resizing_mode({.horizontal = HorizontalFollow::left_right,
                       .vertical = VerticalFollow::top});
  }
}

void MenuFieldBar::draw(look::DrawContext& context) {
  (void)relayout_if_needed();

  gfx::Rect rect(bounds());
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  if (is_focus()) {
    flags |= look::ControlState::focused;
  }
  if (is_inside_) {
    flags |= look::ControlState::hover;
  }

  look().draw_menu_field_background(
      context, rect, context.palette.get(look::ColorRole::control_background),
      show_pop_up_marker_, flags);

  draw_items(context);
}

void MenuFieldBar::mouse_down(gfx::Point where) {
  // Haiku's _BMCFilter_: the menu field handles it.
  if (menu_field_ != nullptr) {
    menu_field_->mouse_down(convert_to_parent(where));
  }
}

void MenuFieldBar::mouse_moved(gfx::Point where, MouseTransit transit,
                               const Message* /* dragged*/) {
  const bool inside =
      transit != MouseTransit::exited && bounds().contains(where);
  if (inside != is_inside_) {
    is_inside_ = inside;
    invalidate();
  }
}

void MenuFieldBar::frame_resized(float width, float height) {
  // we need to take care of cleaning up the parent menu field
  if (window() != nullptr && menu_field_ != nullptr) {
    menu_field_->invalidate();
  }

  widgets::MenuBar::frame_resized(width, height);
}

void MenuFieldBar::make_focus(bool focused) {
  if (is_focus() == focused) {
    return;
  }

  widgets::MenuBar::make_focus(focused);
}

void MenuFieldBar::set_max_content_width(float width) {
  float left = 0.0F;
  float right = 0.0F;
  get_item_margins(&left, nullptr, &right, nullptr);

  widgets::MenuBar::set_max_content_width(width - (left + right));
}

void MenuFieldBar::set_enabled(bool enabled) {
  if (menu_field_ != nullptr) {
    menu_field_->set_enabled(enabled);
  }

  widgets::MenuBar::set_enabled(enabled);
}

void MenuFieldBar::get_preferred_size(float* width, float* height) {
  widgets::MenuBar::get_preferred_size(width, height);
  // NewGUI: the look may set the menu field's height (18.13)
  if (height != nullptr) {
    if (const std::optional<float> look_height = look().control_height(
            look::ControlKind::menu_field, text::TextSystem::get_default())) {
      *height = std::max(0.0F, *look_height - (2 * menu_field_margin));
    }
  }
}

gfx::Size MenuFieldBar::min_size() {
  gfx::Size size{};
  get_preferred_size(&size.w, &size.h);
  if (show_pop_up_marker_) {
    // account for popup indicator + a few pixels margin
    size.w += pop_up_indicator_width;
  }

  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size MenuFieldBar::max_size() {
  // The maximum width of a normal MenuBar is unlimited, but we want it
  // limited.
  gfx::Size size{};
  get_preferred_size(&size.w, &size.h);

  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

void MenuFieldBar::init() {
  set_flags(flags() | ViewFlag::frame_events | ViewFlag::full_update_on_resize);
  set_border(widgets::MenuBarBorder::contents);

  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;
  get_item_margins(&left, &top, &right, &bottom);

  // Haiku: one pixel less at the top and the bottom, so that the MenuField's
  // label and the super-item of the menu bar align vertically.
  top++;
  bottom--;

  left = right = look().default_label_spacing(text::TextSystem::get_default());
  set_item_margins(left, top,
                   right + (show_pop_up_marker_ ? pop_up_indicator_width : 0),
                   bottom);
}

void MenuFieldBar::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui::widgets::details
