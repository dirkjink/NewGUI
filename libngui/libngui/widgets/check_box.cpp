/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/CheckBox.cpp (commit b1d497bb69).
 * NewGUI (see check_box.hpp): asynchronous tracking only, no icons, archiving
 * or scripting. Sizes are pixel counts (Haiku's plus 1); the box frame is
 * Haiku's inclusive one as a half-open rectangle, on the same pixels.
 * Measured with TextSystem::get_default() in the view's font (BView::SetFont();
 * the plain role without one).
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/check_box.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

namespace {

// The least height of a check box made with a frame (its constructor).
float minimum_height() {
  const text::FontHeight font_height =
      text::TextSystem::get_default().height(text::FontRole::plain);
  // NewGUI: a pixel count
  return std::ceil(6.0f + font_height.ascent + font_height.descent) + 1;
}

}  // namespace

CheckBox::CheckBox(gfx::Rect frame, std::string_view name,
                   std::string_view label, std::unique_ptr<Message> message,
                   BResizingMode resizing_mode, BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags) {
  frame_height_ = Bounds().height();
  // Resize to minimum height if needed
  const float min_height = minimum_height();
  if (Bounds().height() < min_height) {
    ResizeTo(Bounds().width(), min_height);
  }
}

CheckBox::CheckBox(std::string_view name, std::string_view label,
                   std::unique_ptr<Message> message, BViewFlags flags)
    : Control(name, label, std::move(message),
              flags | BViewFlag::WillDraw | BViewFlag::Navigable) {}

CheckBox::CheckBox(std::string_view label, std::unique_ptr<Message> message)
    : Control("", label, std::move(message),
              BViewFlag::WillDraw | BViewFlag::Navigable) {}

CheckBox::~CheckBox() {}

void CheckBox::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (outlined_) {
    flags |= look::ControlState::clicked;
  }

  gfx::Rect check_box_rect(check_box_frame());
  gfx::Rect rect(check_box_rect);
  look.draw_check_box(context, rect, base, flags);

  // Haiku: checkBoxRect.right + 1 + spacing, with an inclusive right
  gfx::Rect label_rect = Bounds();
  label_rect.x0 = check_box_rect.x1 + look.default_label_spacing(context.text);

  const gfx::Bitmap* icon = icon_bitmap(BIconState::Inactive, !is_enabled());
  const BAlignment alignment{BHorizontalAlignment::Left,
                             BVerticalAlignment::Middle};
  look.draw_label(context, label(), icon != nullptr ? icon->image() : 0,
                  label_rect, base, flags, alignment);
}

void CheckBox::message_received(Message* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts); a check box
  // made with a frame takes the height its constructor would give it now
  // (18.7)
  if (message->what == msg_look_changed && frame_height_.has_value()) {
    const float height = std::max(*frame_height_, minimum_height());
    if (Bounds().height() != height) {
      ResizeTo(Bounds().width(), height);
    }
  }
  Control::message_received(message);
}

void CheckBox::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (!is_enabled()) {
      return;
    }

    set_value(next_state());
    (void)invoke();
  } else {
    // skip the Control implementation
    BView::KeyDown(bytes);  // NOLINT(bugprone-parent-virtual-call): past
                            // Control, as in Haiku
  }
}

void CheckBox::MouseDown(gfx::Point /* where*/) {
  if (!is_enabled()) {
    return;
  }

  outlined_ = true;

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  Invalidate();
  set_tracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void CheckBox::MouseUp(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  bool inside = Bounds().contains(where);

  if (outlined_ != inside) {
    outlined_ = inside;
    Invalidate();
  }

  if (outlined_) {
    outlined_ = false;
    set_value(next_state());
    (void)invoke();
  } else {
    Invalidate();
  }

  set_tracking(false);
}

void CheckBox::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                          const Message* /* dragMessage*/) {
  if (!is_tracking()) {
    return;
  }

  bool inside = Bounds().contains(where);

  if (outlined_ != inside) {
    outlined_ = inside;
    Invalidate();
  }
}

void CheckBox::GetPreferredSize(float* width, float* height) {
  validate_preferred_size();

  if (width) {
    *width = preferred_size_.w;
  }

  if (height) {
    *height = preferred_size_.h;
  }
}

gfx::Size CheckBox::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           validate_preferred_size());
}

gfx::Size CheckBox::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           validate_preferred_size());
}

gfx::Size CheckBox::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           validate_preferred_size());
}

BAlignment CheckBox::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

void CheckBox::set_value(std::int32_t value) {
  // We only accept three possible values.
  switch (value) {
    case control_off:
    case control_on:
    case control_partially_on:
      break;
    default:
      value = control_on;
      break;
  }

  if (value != this->value()) {
    Control::set_value_no_update(value);
    Invalidate();
  }
}

bool CheckBox::is_partial_state_to_off() const { return partial_to_off_; }

void CheckBox::set_partial_state_to_off(bool partial_to_off) {
  partial_to_off_ = partial_to_off;
}

void CheckBox::LayoutInvalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  preferred_size_ = layout::unset_size;
}

gfx::Rect CheckBox::check_box_frame(const text::FontHeight& font_height) const {
  // NewGUI: the look may set the side of the box and keep room around it
  // for the focus ring (18.14); Haiku's size mirrors the room (left and
  // top) to the right and bottom
  const look::Insets room =
      Look().mark_focus_insets(text::TextSystem::get_default());
  const float left =
      std::isfinite(room.left) ? std::max(0.0f, room.left) : 0.0f;
  const float top = std::isfinite(room.top) ? std::max(2.0f, room.top) : 2.0f;
  if (const std::optional<float> side = Look().control_height(
          look::ControlKind::check_box, text::TextSystem::get_default())) {
    return {left, top, left + *side, top + *side};
  }
  // Haiku's BRect(0, 2, ceilf(3 + ascent), ceilf(5 + ascent)), inclusive
  return {left, top, left + std::ceil(3.0f + font_height.ascent) + 1,
          top - 2.0f + std::ceil(5.0f + font_height.ascent) + 1};
}

gfx::Rect CheckBox::check_box_frame() const {
  return check_box_frame(
      detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default()));
}

gfx::Size CheckBox::validate_preferred_size() {
  if (!layout::LayoutUtils::is_set(preferred_size_.w)) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const text::FontHeight font_height =
        detail::ViewText::Height(_OwnFont(), text);

    // Haiku: rect.right + rect.left and rect.bottom + rect.top of its
    // inclusive box frame
    gfx::Rect rect(check_box_frame(font_height));
    float width = (rect.x1 - 1) + rect.x0;
    float height = (rect.y1 - 1) + rect.y0;

    const gfx::Bitmap* icon = icon_bitmap(BIconState::Inactive);
    if (icon != nullptr) {
      width += Look().default_label_spacing(text) + icon->bounds().width();
      // Haiku: the icon's inclusive height
      height = std::max(height, icon->bounds().height() - 1);
    }

    if (!label().empty()) {
      width += Look().default_label_spacing(text) +
               std::ceil(detail::ViewText::Width(_OwnFont(), text, label()));
      height = std::max(
          height, std::ceil(6.0f + font_height.ascent + font_height.descent));
    }

    // NewGUI: pixel counts
    preferred_size_ = {width + 1, height + 1};

    ResetLayoutInvalidation();
  }

  return preferred_size_;
}

std::int32_t CheckBox::next_state() const {
  switch (value()) {
    case control_off:
      return control_on;
    case control_partially_on:
      return partial_to_off_ ? control_off : control_on;
    case control_on:
    default:
      return control_off;
  }
}

// #pragma mark - accessibility

void CheckBox::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::check_box;
  if (value() == control_on) {
    info->states |= accessibility::AccessibleState::checked;
  } else if (value() == control_partially_on) {
    info->states |= accessibility::AccessibleState::mixed;
  }
}

std::expected<void, Error> CheckBox::set_icon(const gfx::Bitmap* bitmap,
                                              BIconFlags flags) {
  return Control::set_icon(bitmap, flags | BIconFlag::CreateDisabled);
}

}  // namespace ngui::widgets
