/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/BMCPrivate.cpp (commit
 * b1d497bb69), _BMCMenuBar_, without archiving. NewGUI:
 * - _BMCFilter_ (a mouse down on the bar goes to the menu field) is
 *   MouseDown().
 * - Draw() does not resize the bar (Haiku corrected its width there in
 *   frame mode); MenuField::FrameResized() keeps a fixed bar's width.
 * - FrameResized() invalidates the whole menu field instead of its edges.
 * - No 'TICK' message (no BMessageRunner sends it).
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Marc Flerackers, mflerackers@androme.be
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/private/menu_field_bar.hpp>

#include <algorithm>
#include <optional>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/window.hpp>

namespace ngui::widgets::details {

namespace {

constexpr float pop_up_indicator_width = 13.0f;

}  // namespace

MenuFieldBar::MenuFieldBar(gfx::Rect frame, bool fixed_size,
                           widgets::MenuField* menu_field)
    : widgets::MenuBar(frame, "_mc_mb_", kFollowLeftTop,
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

void MenuFieldBar::AttachedToWindow() {
  menu_field_ = static_cast<widgets::MenuField*>(Parent());

  // Don't cause the KeyMenuBar to change by being attached
  widgets::MenuBar* menu_bar = Window()->KeyMenuBar();
  widgets::MenuBar::AttachedToWindow();
  Window()->SetKeyMenuBar(menu_bar);

  if (fixed_size_ && !Flags().Has(BViewFlag::SupportsLayout)) {
    SetResizingMode({BHorizontalFollow::LeftRight, BVerticalFollow::Top});
  }
}

void MenuFieldBar::Draw(look::DrawContext& context) {
  (void)relayout_if_needed();

  gfx::Rect rect(Bounds());
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  if (IsFocus()) {
    flags |= look::ControlState::focused;
  }
  if (is_inside_) {
    flags |= look::ControlState::hover;
  }

  Look().draw_menu_field_background(
      context, rect, context.palette.get(look::ColorRole::control_background),
      show_pop_up_marker_, flags);

  draw_items(context);
}

void MenuFieldBar::MouseDown(gfx::Point where) {
  // Haiku's _BMCFilter_: the menu field handles it.
  if (menu_field_ != nullptr) {
    menu_field_->MouseDown(ConvertToParent(where));
  }
}

void MenuFieldBar::MouseMoved(gfx::Point where, BMouseTransit transit,
                              const BMessage* /* dragMessage*/) {
  bool inside = transit != BMouseTransit::Exited && Bounds().contains(where);
  if (inside != is_inside_) {
    is_inside_ = inside;
    Invalidate();
  }
}

void MenuFieldBar::FrameResized(float width, float height) {
  // we need to take care of cleaning up the parent menu field
  if (Window() != nullptr && menu_field_ != nullptr) {
    menu_field_->Invalidate();
  }

  widgets::MenuBar::FrameResized(width, height);
}

void MenuFieldBar::MakeFocus(bool focused) {
  if (IsFocus() == focused) {
    return;
  }

  widgets::MenuBar::MakeFocus(focused);
}

void MenuFieldBar::set_max_content_width(float width) {
  float left;
  float right;
  get_item_margins(&left, nullptr, &right, nullptr);

  widgets::MenuBar::set_max_content_width(width - (left + right));
}

void MenuFieldBar::set_enabled(bool enabled) {
  if (menu_field_ != nullptr) {
    menu_field_->set_enabled(enabled);
  }

  widgets::MenuBar::set_enabled(enabled);
}

void MenuFieldBar::GetPreferredSize(float* width, float* height) {
  widgets::MenuBar::GetPreferredSize(width, height);
  // NewGUI: the look may set the menu field's height (18.13)
  if (height != nullptr) {
    if (const std::optional<float> look_height = Look().control_height(
            look::ControlKind::menu_field, text::TextSystem::get_default())) {
      *height = std::max(0.0f, *look_height - 2 * menu_field_margin);
    }
  }
}

gfx::Size MenuFieldBar::MinSize() {
  gfx::Size size;
  GetPreferredSize(&size.w, &size.h);
  if (show_pop_up_marker_) {
    // account for popup indicator + a few pixels margin
    size.w += pop_up_indicator_width;
  }

  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size MenuFieldBar::MaxSize() {
  // The maximum width of a normal MenuBar is unlimited, but we want it
  // limited.
  gfx::Size size;
  GetPreferredSize(&size.w, &size.h);

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), size);
}

void MenuFieldBar::init() {
  SetFlags(Flags() | BViewFlag::FrameEvents | BViewFlag::FullUpdateOnResize);
  set_border(widgets::MenuBarBorder::contents);

  float left, top, right, bottom;
  get_item_margins(&left, &top, &right, &bottom);

  // TODO: Fix content location properly. This is just a quick fix to
  // make the MenuField label and the super-item of the MenuBar
  // align vertically.
  top++;
  bottom--;

  left = right = Look().default_label_spacing(text::TextSystem::get_default());
  set_item_margins(left, top,
                   right + (show_pop_up_marker_ ? pop_up_indicator_width : 0),
                   bottom);
}

void MenuFieldBar::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui::widgets::details
