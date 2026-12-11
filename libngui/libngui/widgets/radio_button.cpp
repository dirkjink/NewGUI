/*
 * Copyright 2001-2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/RadioButton.cpp (commit b1d497bb69).
 * NewGUI (see radio_button.hpp): asynchronous tracking only; vertically
 * centered in a layout; no icons, archiving, scripting, or GroupBox cases yet.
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

namespace ngui::widgets {

RadioButton::RadioButton(gfx::Rect frame, std::string_view name,
                         std::string_view label,
                         std::unique_ptr<BMessage> message,
                         BResizingMode resizing_mode, BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | BViewFlag::FrameEvents) {
  // Resize to minimum height if needed for BeOS compatibility
  float min_height;
  GetPreferredSize(nullptr, &min_height);
  if (Bounds().height() < min_height) {
    ResizeTo(Bounds().width(), min_height);
  }
}

RadioButton::RadioButton(std::string_view name, std::string_view label,
                         std::unique_ptr<BMessage> message, BViewFlags flags)
    : Control(name, label, std::move(message), flags | BViewFlag::FrameEvents) {
}

RadioButton::RadioButton(std::string_view label,
                         std::unique_ptr<BMessage> message)
    : Control("", label, std::move(message),
              BViewFlag::WillDraw | BViewFlag::Navigable |
                  BViewFlag::FrameEvents) {}

RadioButton::~RadioButton() {}

void RadioButton::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  // its size depends on the text height
  const text::FontHeight font_height =
      detail::ViewText::Height(_OwnFont(), context.text);

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (outlined_) {
    flags |= look::ControlState::clicked;
  }

  gfx::Rect knob_rect(knob_frame(font_height));
  gfx::Rect rect(knob_rect);
  look.draw_radio_button(context, rect, base, flags);

  // Haiku: knobRect.right + 1 + spacing, with an inclusive right
  gfx::Rect label_rect = Bounds();
  label_rect.x0 = knob_rect.x1 + look.default_label_spacing(context.text);

  const gfx::Bitmap* icon = icon_bitmap(BIconState::Inactive, !is_enabled());
  const BAlignment alignment{BHorizontalAlignment::Left,
                             BVerticalAlignment::Middle};
  look.draw_label(context, label(), icon != nullptr ? icon->image() : 0,
                  label_rect, base, flags, alignment);
}

void RadioButton::MouseDown(gfx::Point /* where*/) {
  if (!is_enabled()) {
    return;
  }

  outlined_ = true;

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  Invalidate();
  set_tracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void RadioButton::KeyDown(std::string_view bytes) {
  // TODO: Add selecting the next button functionality (navigating radio
  // buttons with the cursor keys)!
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    // override B_RETURN, which Control would use to toggle the value
    // but we don't allow setting the control to "off", only "on"
    if (is_enabled() && !value()) {
      set_value(control_on);
      (void)Invoke();
    }
  } else {
    Control::KeyDown(bytes);
  }
}

void RadioButton::set_value(std::int32_t value) {
  if (value != this->value()) {
    Control::set_value_no_update(value);
    Invalidate();
  }

  if (value == 0) {
    return;
  }

  // turn off the other radio buttons among the siblings
  // (NewGUI: the GroupBox cases come with GroupBox)
  BView* parent = Parent();
  BView* child = nullptr;

  if (parent != nullptr) {
    child = parent->ChildAt(0);
  } else if (Window() != nullptr) {
    child = Window()->ChildAt(0);
  }

  while (child != nullptr) {
    RadioButton* radio = dynamic_cast<RadioButton*>(child);
    if (radio != nullptr && (radio != this)) {
      radio->set_value(control_off);
    }

    child = child->NextSibling();
  }
}

void RadioButton::GetPreferredSize(float* width, float* height) {
  const text::TextSystem& text = text::TextSystem::get_default();
  const text::FontHeight font_height =
      detail::ViewText::Height(_OwnFont(), text);

  // Haiku: rect.right + rect.left and rect.bottom + rect.top of its
  // inclusive knob frame
  gfx::Rect rect(knob_frame(font_height));
  float preferred_width = (rect.x1 - 1) + rect.x0;
  float preferred_height = (rect.y1 - 1) + rect.y0;

  const gfx::Bitmap* icon = icon_bitmap(BIconState::Inactive);
  if (icon != nullptr) {
    preferred_width +=
        Look().default_label_spacing(text) + icon->bounds().width();
    // Haiku: the icon's inclusive preferred_height
    preferred_height = std::max(preferred_height, icon->bounds().height() - 1);
  }

  if (!label().empty()) {
    preferred_width +=
        Look().default_label_spacing(text) +
        std::ceil(detail::ViewText::Width(_OwnFont(), text, label()));
    preferred_height =
        std::max(preferred_height,
                 std::ceil(6.0f + font_height.ascent + font_height.descent));
  }

  // NewGUI: pixel counts
  if (width != nullptr) {
    *width = preferred_width + 1;
  }

  if (height != nullptr) {
    *height = preferred_height + 1;
  }
}

void RadioButton::MouseUp(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  outlined_ = Bounds().contains(where);
  if (outlined_) {
    outlined_ = false;
    if (value() != control_on) {
      set_value(control_on);
      (void)Invoke();
    }
  }
  Invalidate();

  set_tracking(false);
}

void RadioButton::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                             const BMessage* /* dragMessage*/) {
  if (!is_tracking()) {
    return;
  }

  bool inside = Bounds().contains(where);

  if (outlined_ != inside) {
    outlined_ = inside;
    Invalidate();
  }
}

void RadioButton::FrameResized(float new_width, float new_height) {
  Invalidate();
  Control::FrameResized(new_width, new_height);
}

gfx::Size RadioButton::MaxSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           gfx::Size{width, height});
}

BAlignment RadioButton::LayoutAlignment() {
  // NewGUI: vertically centered (Haiku: unset, see radio_button.hpp)
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

gfx::Rect RadioButton::knob_frame() const {
  return knob_frame(
      detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default()));
}

gfx::Rect RadioButton::knob_frame(const text::FontHeight& font_height) const {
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
  // Same as CheckBox: Haiku's BRect(0, 2, ceilf(3 + ascent),
  // ceilf(5 + ascent)), inclusive
  return {left, top, left + std::ceil(3.0f + font_height.ascent) + 1,
          top - 2.0f + std::ceil(5.0f + font_height.ascent) + 1};
}

// #pragma mark - accessibility

void RadioButton::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::radio_button;
  if (value() == control_on) {
    info->states |= accessibility::AccessibleState::checked;
  }
}

std::expected<void, Error> RadioButton::set_icon(const gfx::Bitmap* bitmap,
                                                 BIconFlags flags) {
  return Control::set_icon(bitmap, flags | BIconFlag::CreateDisabled);
}

}  // namespace ngui::widgets
