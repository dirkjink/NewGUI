// SPDX-FileCopyrightText: 2001-2008 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/RadioButton.cpp (commit b1d497bb69).
// NewGUI: asynchronous tracking only; vertically centered in a layout; no
// archiving; set_value() looks for the other radio buttons among the
// siblings only (Haiku's cases for a parent BBox are not ported). The icon is
// Control's (set_icon()), drawn beside the label and counted in the preferred
// size; scripting is Control's.
// Sizes are pixel counts (Haiku's plus 1); the knob frame is Haiku's
// inclusive one as a half-open rectangle, on the same pixels.

#include <libngui/widgets/radio_button.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/private/press.hpp>
#include <libngui/widgets/private/view_text.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets {

RadioButton::RadioButton(gfx::Rect frame, std::string_view name,
                         std::string_view label,
                         std::unique_ptr<Message> message,
                         ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | ViewFlag::frame_events) {
  frame_height_ = bounds().height();
  // Resize to minimum height if needed for BeOS compatibility
  float min_height = 0.0F;
  RadioButton::get_preferred_size(nullptr, &min_height);
  if (bounds().height() < min_height) {
    resize_to(bounds().width(), min_height);
  }
}

RadioButton::RadioButton(std::string_view name, std::string_view label,
                         std::unique_ptr<Message> message, ViewFlags flags)
    : Control(name, label, std::move(message), flags | ViewFlag::frame_events) {
}

RadioButton::RadioButton(std::string_view label,
                         std::unique_ptr<Message> message)
    : Control(
          "", label, std::move(message),
          ViewFlag::will_draw | ViewFlag::navigable | ViewFlag::frame_events) {}

void RadioButton::draw(look::DrawContext& context) {
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));

  // its size depends on the text height
  const text::FontHeight font_height =
      details::ViewText::height(own_font(), context.text);

  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags = look_state();
  if (outlined_) {
    flags |= look::ControlState::clicked;
  }
  if (hover_) {
    flags |= look::ControlState::hover;
  }

  const gfx::Rect knob_rect(knob_frame(font_height));
  gfx::Rect rect(knob_rect);
  look.draw_radio_button(context, rect, base, flags);

  // Haiku: knobRect.right + 1 + spacing, with an inclusive right
  gfx::Rect label_rect = bounds();
  label_rect.x0 = knob_rect.x1 + look.default_label_spacing(context.text);

  prepare_icon(context.scale);
  const gfx::Bitmap* icon = icon_bitmap(IconState::inactive, !is_enabled());
  const layout::Alignment alignment{
      .horizontal = layout::HorizontalAlignment::left,
      .vertical = layout::VerticalAlignment::middle};
  look.draw_label(context, label(), icon != nullptr ? icon->image() : 0,
                  label_rect, base, flags, alignment);
}

void RadioButton::message_received(Message* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts); a radio button
  // made with a frame takes the height its constructor would give it now
  // (18.7)
  if (message->what == msg_look_changed && frame_height_.has_value()) {
    const float frame_height = *frame_height_;
    float min_height = 0.0F;
    RadioButton::get_preferred_size(nullptr, &min_height);
    const float height = std::max(frame_height, min_height);
    if (bounds().height() != height) {
      resize_to(bounds().width(), height);
    }
  }
  Control::message_received(message);
}

void RadioButton::mouse_down(gfx::Point /* where*/) {
  if (!is_enabled()) {
    return;
  }

  outlined_ = true;

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  invalidate();
  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
}

void RadioButton::key_down(std::string_view bytes) {
  // The cursor keys do not move between the radio buttons of a group (as in
  // Haiku); Tab reaches each of them.
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    // override B_RETURN, which Control would use to toggle the value
    // but we don't allow setting the control to "off", only "on"
    if (is_enabled() && (value() == 0)) {
      set_value(control_on);
      (void)invoke();
    }
  } else {
    Control::key_down(bytes);
  }
}

void RadioButton::set_value(std::int32_t value) {
  // NewGUI: on or off, as Switch (API consistency analysis 2026-12-16T15-02-14,
  // finding 72)
  value = value == control_off ? control_off : control_on;
  if (value != this->value()) {
    Control::set_value_no_update(value);
    invalidate();
  }

  if (value == 0) {
    return;
  }

  // turn off the other radio buttons among the siblings
  // (NewGUI: Haiku's cases for a parent BBox are not ported)
  View* parent = this->parent();
  View* child = nullptr;

  if (parent != nullptr) {
    child = parent->child_at(0);
  } else if (window() != nullptr) {
    child = window()->child_at(0);
  }

  while (child != nullptr) {
    auto* radio = dynamic_cast<RadioButton*>(child);
    if (radio != nullptr && (radio != this)) {
      radio->set_value(control_off);
    }

    child = child->next_sibling();
  }
}

void RadioButton::get_preferred_size(float* width, float* height) {
  const text::TextSystem& text = text::TextSystem::get_default();
  const text::FontHeight font_height =
      details::ViewText::height(own_font(), text);

  // Haiku: rect.right + rect.left and rect.bottom + rect.top of its
  // inclusive knob frame
  const gfx::Rect rect(knob_frame(font_height));
  float preferred_width = (rect.x1 - 1) + rect.x0;
  float preferred_height = (rect.y1 - 1) + rect.y0;

  const gfx::Bitmap* icon = icon_bitmap(IconState::inactive);
  if (icon != nullptr) {
    preferred_width +=
        look().default_label_spacing(text) + icon->logical_size().w;
    // Haiku: the icon's inclusive preferred_height
    preferred_height = std::max(preferred_height, icon->logical_size().h - 1);
  }

  if (!label().empty()) {
    preferred_width +=
        look().default_label_spacing(text) +
        std::ceil(details::ViewText::width(own_font(), text, label()));
    preferred_height =
        std::max(preferred_height,
                 std::ceil(6.0F + font_height.ascent + font_height.descent));
  }

  // NewGUI: pixel counts
  if (width != nullptr) {
    *width = preferred_width + 1;
  }

  if (height != nullptr) {
    *height = preferred_height + 1;
  }
}

void RadioButton::mouse_up(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  set_tracking(false);
  outlined_ = false;
  invalidate();
  if (details::press_holds(*this, where) && value() != control_on) {
    set_value(control_on);
    (void)invoke();
  }
}

void RadioButton::mouse_moved(gfx::Point where, MouseTransit transit,
                              const Message* /* dragged*/) {
  details::follow_hover(*this, bounds(), where, transit, hover_);
  if (!is_tracking()) {
    return;
  }

  details::follow_press(*this, where, outlined_);
}

void RadioButton::cancel_press() { outlined_ = false; }

void RadioButton::frame_resized(float new_width, float new_height) {
  invalidate();
  Control::frame_resized(new_width, new_height);
}

gfx::Size RadioButton::max_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(explicit_max_size(),
                                           gfx::Size{width, height});
}

layout::Alignment RadioButton::layout_alignment() {
  // NewGUI: vertically centered (Haiku: unset, see radio_button.hpp)
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(),
      layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                        .vertical = layout::VerticalAlignment::middle});
}

gfx::Rect RadioButton::knob_frame(const text::FontHeight& font_height) const {
  // NewGUI: the look may set the side of the box and keep room around it
  // for the focus ring (18.14); Haiku's size mirrors the room (left and
  // top) to the right and bottom
  const look::Insets room =
      look().mark_focus_insets(text::TextSystem::get_default());
  const float left =
      std::isfinite(room.left) ? std::max(0.0F, room.left) : 0.0F;
  const float top = std::isfinite(room.top) ? std::max(2.0F, room.top) : 2.0F;
  if (const std::optional<float> side = look().control_height(
          look::ControlKind::radio_button, text::TextSystem::get_default())) {
    return {left, top, left + *side, top + *side};
  }
  // Same as CheckBox: Haiku's BRect(0, 2, ceilf(3 + ascent),
  // ceilf(5 + ascent)), inclusive
  return {left, top, left + std::ceil(3.0F + font_height.ascent) + 1,
          top - 2.0F + std::ceil(5.0F + font_height.ascent) + 1};
}

void RadioButton::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::radio_button;
  if (value() == control_on) {
    info->states |= accessibility::AccessibleState::checked;
  }
}

std::expected<void, Error> RadioButton::set_icon(const gfx::Bitmap* bitmap,
                                                 IconFlags flags) {
  return Control::set_icon(bitmap, flags | IconFlag::create_disabled);
}

std::expected<void, Error> RadioButton::set_icon(const gfx::Icon& icon,
                                                 IconFlags flags) {
  return Control::set_icon(icon, flags | IconFlag::create_disabled);
}

}  // namespace ngui::widgets
