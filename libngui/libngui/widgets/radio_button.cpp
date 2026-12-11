/*
 * Copyright 2001-2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/RadioButton.cpp (commit b1d497bb69).
 * NewGUI (see radio_button.hpp): asynchronous tracking only; vertically
 * centered in a layout; no icons, archiving, scripting, or BBox cases yet.
 * Sizes are pixel counts (Haiku's plus 1); the knob frame is Haiku's
 * inclusive one as a half-open rectangle, on the same pixels.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/radio_button.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui {

BRadioButton::BRadioButton(gfx::Rect frame, std::string_view name,
                           std::string_view label,
                           std::unique_ptr<BMessage> message,
                           BResizingMode resizingMode, BViewFlags flags)
    : BControl(frame, name, label, std::move(message), resizingMode,
               flags | BViewFlag::FrameEvents) {
  // Resize to minimum height if needed for BeOS compatibility
  float minHeight;
  GetPreferredSize(nullptr, &minHeight);
  if (Bounds().height() < minHeight) {
    ResizeTo(Bounds().width(), minHeight);
  }
}

BRadioButton::BRadioButton(std::string_view name, std::string_view label,
                           std::unique_ptr<BMessage> message, BViewFlags flags)
    : BControl(name, label, std::move(message),
               flags | BViewFlag::FrameEvents) {}

BRadioButton::BRadioButton(std::string_view label,
                           std::unique_ptr<BMessage> message)
    : BControl("", label, std::move(message),
               BViewFlag::WillDraw | BViewFlag::Navigable |
                   BViewFlag::FrameEvents) {}

BRadioButton::~BRadioButton() {}

void BRadioButton::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  // its size depends on the text height
  const text::FontHeight fontHeight =
      detail::ViewText::Height(_OwnFont(), context.text);

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (fOutlined) {
    flags |= look::ControlState::clicked;
  }

  gfx::Rect knobRect(_KnobFrame(fontHeight));
  gfx::Rect rect(knobRect);
  look.draw_radio_button(context, rect, base, flags);

  // Haiku: knobRect.right + 1 + spacing, with an inclusive right
  gfx::Rect labelRect = Bounds();
  labelRect.x0 = knobRect.x1 + look.default_label_spacing(context.text);

  const gfx::Bitmap* icon = IconBitmap(BIconState::Inactive, !IsEnabled());
  const BAlignment alignment{BHorizontalAlignment::Left,
                             BVerticalAlignment::Middle};
  look.draw_label(context, Label(), icon != nullptr ? icon->image() : 0,
                  labelRect, base, flags, alignment);
}

void BRadioButton::MouseDown(gfx::Point /* where*/) {
  if (!IsEnabled()) {
    return;
  }

  fOutlined = true;

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  Invalidate();
  SetTracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void BRadioButton::KeyDown(std::string_view bytes) {
  // TODO: Add selecting the next button functionality (navigating radio
  // buttons with the cursor keys)!
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    // override B_RETURN, which BControl would use to toggle the value
    // but we don't allow setting the control to "off", only "on"
    if (IsEnabled() && !Value()) {
      SetValue(kControlOn);
      (void)Invoke();
    }
  } else {
    BControl::KeyDown(bytes);
  }
}

void BRadioButton::SetValue(int32 value) {
  if (value != Value()) {
    BControl::SetValueNoUpdate(value);
    Invalidate();
  }

  if (value == 0) {
    return;
  }

  // turn off the other radio buttons among the siblings
  // (NewGUI: the BBox cases come with BBox)
  BView* parent = Parent();
  BView* child = nullptr;

  if (parent != nullptr) {
    child = parent->ChildAt(0);
  } else if (Window() != nullptr) {
    child = Window()->ChildAt(0);
  }

  while (child != nullptr) {
    BRadioButton* radio = dynamic_cast<BRadioButton*>(child);
    if (radio != nullptr && (radio != this)) {
      radio->SetValue(kControlOff);
    }

    child = child->NextSibling();
  }
}

void BRadioButton::GetPreferredSize(float* _width, float* _height) {
  const text::TextSystem& text = text::TextSystem::get_default();
  const text::FontHeight fontHeight =
      detail::ViewText::Height(_OwnFont(), text);

  // Haiku: rect.right + rect.left and rect.bottom + rect.top of its
  // inclusive knob frame
  gfx::Rect rect(_KnobFrame(fontHeight));
  float width = (rect.x1 - 1) + rect.x0;
  float height = (rect.y1 - 1) + rect.y0;

  const gfx::Bitmap* icon = IconBitmap(BIconState::Inactive);
  if (icon != nullptr) {
    width += Look().default_label_spacing(text) + icon->bounds().width();
    // Haiku: the icon's inclusive height
    height = std::max(height, icon->bounds().height() - 1);
  }

  if (!Label().empty()) {
    width += Look().default_label_spacing(text) +
             std::ceil(detail::ViewText::Width(_OwnFont(), text, Label()));
    height = std::max(height,
                      std::ceil(6.0f + fontHeight.ascent + fontHeight.descent));
  }

  // NewGUI: pixel counts
  if (_width != nullptr) {
    *_width = width + 1;
  }

  if (_height != nullptr) {
    *_height = height + 1;
  }
}

void BRadioButton::MouseUp(gfx::Point where) {
  if (!IsTracking()) {
    return;
  }

  fOutlined = Bounds().contains(where);
  if (fOutlined) {
    fOutlined = false;
    if (Value() != kControlOn) {
      SetValue(kControlOn);
      (void)Invoke();
    }
  }
  Invalidate();

  SetTracking(false);
}

void BRadioButton::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                              const BMessage* /* dragMessage*/) {
  if (!IsTracking()) {
    return;
  }

  bool inside = Bounds().contains(where);

  if (fOutlined != inside) {
    fOutlined = inside;
    Invalidate();
  }
}

void BRadioButton::FrameResized(float newWidth, float newHeight) {
  Invalidate();
  BControl::FrameResized(newWidth, newHeight);
}

gfx::Size BRadioButton::MaxSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           gfx::Size{width, height});
}

BAlignment BRadioButton::LayoutAlignment() {
  // NewGUI: vertically centered (Haiku: unset, see radio_button.hpp)
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

gfx::Rect BRadioButton::_KnobFrame() const {
  return _KnobFrame(
      detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default()));
}

gfx::Rect BRadioButton::_KnobFrame(const text::FontHeight& fontHeight) const {
  // NewGUI: the look may set the side of the box and keep room around it
  // for the focus ring (18.14); Haiku's size mirrors the room (left and
  // top) to the right and bottom
  const look::Insets room =
      Look().mark_focus_insets(text::TextSystem::get_default());
  const float left =
      std::isfinite(room.left) ? std::max(0.0f, room.left) : 0.0f;
  const float top = std::isfinite(room.top) ? std::max(2.0f, room.top) : 2.0f;
  if (const std::optional<float> side = Look().control_height(
          look::ControlKind::radio_button, text::TextSystem::get_default())) {
    return {left, top, left + *side, top + *side};
  }
  // Same as BCheckBox: Haiku's BRect(0, 2, ceilf(3 + ascent),
  // ceilf(5 + ascent)), inclusive
  return {left, top, left + std::ceil(3.0f + fontHeight.ascent) + 1,
          top - 2.0f + std::ceil(5.0f + fontHeight.ascent) + 1};
}

// #pragma mark - accessibility

void BRadioButton::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::radio_button;
  if (Value() == kControlOn) {
    info->states |= accessibility::AccessibleState::checked;
  }
}

std::expected<void, Error> BRadioButton::SetIcon(const gfx::Bitmap* bitmap,
                                                 BIconFlags flags) {
  return BControl::SetIcon(bitmap, flags | BIconFlag::CreateDisabled);
}

}  // namespace ngui
