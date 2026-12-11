/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * BSwitch has no Haiku original; it follows BCheckBox (check_box.cpp) in its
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

namespace ngui {

BSwitch::BSwitch(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message, BResizingMode resizingMode,
                 BViewFlags flags)
    : BControl(frame, name, label, std::move(message), resizingMode, flags) {}

BSwitch::BSwitch(std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message, BViewFlags flags)
    : BControl(name, label, std::move(message),
               flags | BViewFlag::WillDraw | BViewFlag::Navigable) {}

BSwitch::~BSwitch() = default;

void BSwitch::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (fPressed) {
    flags |= look::ControlState::clicked;
  }

  const gfx::Rect switchFrame = _SwitchFrame();
  gfx::Rect rect = switchFrame;
  look.draw_switch(context, rect, base, flags);

  if (Label().empty()) {
    return;
  }
  gfx::Rect labelRect = Bounds();
  labelRect.x0 = switchFrame.x1 + look.default_label_spacing(context.text);
  const BAlignment alignment{BHorizontalAlignment::Left,
                             BVerticalAlignment::Middle};
  look.draw_label(context, Label(), labelRect, base, flags, alignment);
}

void BSwitch::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (IsEnabled()) {
      _Toggle();
    }
  } else {
    // skip the BControl implementation, as BCheckBox does
    BView::KeyDown(bytes);  // NOLINT(bugprone-parent-virtual-call): past
                            // BControl, as BCheckBox
  }
}

void BSwitch::MouseDown(gfx::Point /* where*/) {
  if (!IsEnabled()) {
    return;
  }
  fPressed = true;
  Invalidate();
  SetTracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void BSwitch::MouseUp(gfx::Point where) {
  if (!IsTracking()) {
    return;
  }
  const bool inside = Bounds().contains(where);
  fPressed = false;
  if (inside) {
    _Toggle();
  } else {
    Invalidate();
  }
  SetTracking(false);
}

void BSwitch::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                         const BMessage* /* dragMessage*/) {
  if (!IsTracking()) {
    return;
  }
  const bool inside = Bounds().contains(where);
  if (fPressed != inside) {
    fPressed = inside;
    Invalidate();
  }
}

void BSwitch::AttachedToWindow() {
  BControl::AttachedToWindow();
  // the window's look may size it otherwise (18.14, L18)
  InvalidateLayout();
}

void BSwitch::GetPreferredSize(float* width, float* height) {
  const gfx::Size size = _ValidatePreferredSize();
  if (width != nullptr) {
    *width = size.w;
  }
  if (height != nullptr) {
    *height = size.h;
  }
}

gfx::Size BSwitch::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           _ValidatePreferredSize());
}

gfx::Size BSwitch::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           _ValidatePreferredSize());
}

gfx::Size BSwitch::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           _ValidatePreferredSize());
}

BAlignment BSwitch::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

void BSwitch::SetValue(int32 value) {
  value = value == kControlOff ? kControlOff : kControlOn;
  if (value != Value()) {
    BControl::SetValueNoUpdate(value);
    Invalidate();
  }
}

void BSwitch::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::toggle_switch;
  if (Value() == kControlOn) {
    info->states |= accessibility::AccessibleState::checked;
  }
}

void BSwitch::LayoutInvalidated(bool /* descendants*/) {
  fPreferredSize = layout::unset_size;
}

// The switch's own part: the look's size at the left, vertically in the
// middle.
gfx::Rect BSwitch::_SwitchFrame() const {
  const gfx::Size size = Look().switch_size(text::TextSystem::get_default());
  const gfx::Rect bounds = Bounds();
  const float top = std::floor((bounds.y0 + bounds.y1 - size.h) / 2);
  return {bounds.x0, top, bounds.x0 + size.w, top + size.h};
}

gfx::Size BSwitch::_ValidatePreferredSize() {
  if (!layout::LayoutUtils::is_set(fPreferredSize.w)) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const gfx::Size size = Look().switch_size(text);
    float width = size.w;
    float height = size.h;
    if (!Label().empty()) {
      const text::FontHeight fontHeight =
          detail::ViewText::Height(_OwnFont(), text);
      width += Look().default_label_spacing(text) +
               std::ceil(detail::ViewText::Width(_OwnFont(), text, Label()));
      height =
          std::max(height, std::ceil(fontHeight.ascent + fontHeight.descent));
    }
    fPreferredSize = {width, height};
    ResetLayoutInvalidation();
  }
  return fPreferredSize;
}

void BSwitch::_Toggle() {
  SetValue(Value() == kControlOn ? kControlOff : kControlOn);
  (void)Invoke();
}

}  // namespace ngui
