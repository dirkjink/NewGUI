/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Switch has no Haiku original; it follows CheckBox (check_box.cpp) in its
 * handling of the mouse and the keyboard.
 */

#include <libngui/widgets/switch.hpp>

#include <algorithm>
#include <cmath>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

Switch::Switch(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<BMessage> message, BResizingMode resizing_mode,
               BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags) {}

Switch::Switch(std::string_view name, std::string_view label,
               std::unique_ptr<BMessage> message, BViewFlags flags)
    : Control(name, label, std::move(message),
              flags | BViewFlag::WillDraw | BViewFlag::Navigable) {}

Switch::~Switch() = default;

void Switch::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (pressed_) {
    flags |= look::ControlState::clicked;
  }

  const gfx::Rect switch_frame = this->switch_frame();
  gfx::Rect rect = switch_frame;
  look.draw_switch(context, rect, base, flags);

  if (label().empty()) {
    return;
  }
  gfx::Rect label_rect = Bounds();
  label_rect.x0 = switch_frame.x1 + look.default_label_spacing(context.text);
  const BAlignment alignment{BHorizontalAlignment::Left,
                             BVerticalAlignment::Middle};
  look.draw_label(context, label(), label_rect, base, flags, alignment);
}

void Switch::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (is_enabled()) {
      toggle();
    }
  } else {
    // skip the Control implementation, as CheckBox does
    BView::KeyDown(bytes);  // NOLINT(bugprone-parent-virtual-call): past
                            // Control, as CheckBox
  }
}

void Switch::MouseDown(gfx::Point /* where*/) {
  if (!is_enabled()) {
    return;
  }
  pressed_ = true;
  Invalidate();
  set_tracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void Switch::MouseUp(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }
  const bool inside = Bounds().contains(where);
  pressed_ = false;
  if (inside) {
    toggle();
  } else {
    Invalidate();
  }
  set_tracking(false);
}

void Switch::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                        const BMessage* /* dragMessage*/) {
  if (!is_tracking()) {
    return;
  }
  const bool inside = Bounds().contains(where);
  if (pressed_ != inside) {
    pressed_ = inside;
    Invalidate();
  }
}

void Switch::AttachedToWindow() {
  Control::AttachedToWindow();
  // the window's look may size it otherwise (18.14, L18)
  InvalidateLayout();
}

void Switch::GetPreferredSize(float* width, float* height) {
  const gfx::Size size = validate_preferred_size();
  if (width != nullptr) {
    *width = size.w;
  }
  if (height != nullptr) {
    *height = size.h;
  }
}

gfx::Size Switch::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           validate_preferred_size());
}

gfx::Size Switch::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           validate_preferred_size());
}

gfx::Size Switch::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           validate_preferred_size());
}

BAlignment Switch::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

void Switch::set_value(std::int32_t value) {
  value = value == control_off ? control_off : control_on;
  if (value != this->value()) {
    Control::set_value_no_update(value);
    Invalidate();
  }
}

void Switch::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::toggle_switch;
  if (value() == control_on) {
    info->states |= accessibility::AccessibleState::checked;
  }
}

void Switch::LayoutInvalidated(bool /* descendants*/) {
  preferred_size_ = layout::unset_size;
}

// The switch's own part: the look's size at the left, vertically in the
// middle.
gfx::Rect Switch::switch_frame() const {
  const gfx::Size size = Look().switch_size(text::TextSystem::get_default());
  const gfx::Rect bounds = Bounds();
  const float top = std::floor((bounds.y0 + bounds.y1 - size.h) / 2);
  return {bounds.x0, top, bounds.x0 + size.w, top + size.h};
}

gfx::Size Switch::validate_preferred_size() {
  if (!layout::LayoutUtils::is_set(preferred_size_.w)) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const gfx::Size size = Look().switch_size(text);
    float width = size.w;
    float height = size.h;
    if (!label().empty()) {
      const text::FontHeight font_height =
          detail::ViewText::Height(_OwnFont(), text);
      width += Look().default_label_spacing(text) +
               std::ceil(detail::ViewText::Width(_OwnFont(), text, label()));
      height =
          std::max(height, std::ceil(font_height.ascent + font_height.descent));
    }
    preferred_size_ = {width, height};
    ResetLayoutInvalidation();
  }
  return preferred_size_;
}

void Switch::toggle() {
  set_value(value() == control_on ? control_off : control_on);
  (void)Invoke();
}

}  // namespace ngui::widgets
