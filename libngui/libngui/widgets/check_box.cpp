// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/CheckBox.cpp (commit b1d497bb69).
// NewGUI: asynchronous tracking only; no archiving. The icon is Control's
// (set_icon()), drawn beside the label and counted in the preferred size;
// scripting is Control's. Sizes are pixel counts (Haiku's plus 1); the box
// frame is
// Haiku's inclusive one as a half-open rectangle, on the same pixels.
// Measured with TextSystem::get_default() in the view's font (View::set_font();
// the plain role without one).

#include <libngui/widgets/check_box.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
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

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets {

namespace {

// The least height of a check box made with a frame (its constructor).
float minimum_height() {
  const text::FontHeight font_height =
      text::TextSystem::get_default().height(text::FontRole::plain);
  // NewGUI: a pixel count
  return std::ceil(6.0F + font_height.ascent + font_height.descent) + 1;
}

}  // namespace

CheckBox::CheckBox(gfx::Rect frame, std::string_view name,
                   std::string_view label, std::unique_ptr<Message> message,
                   ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags) {
  frame_height_ = bounds().height();
  // Resize to minimum height if needed
  const float min_height = minimum_height();
  if (bounds().height() < min_height) {
    resize_to(bounds().width(), min_height);
  }
}

CheckBox::CheckBox(std::string_view name, std::string_view label,
                   std::unique_ptr<Message> message, ViewFlags flags)
    : Control(name, label, std::move(message),
              flags | ViewFlag::will_draw | ViewFlag::navigable) {}

CheckBox::CheckBox(std::string_view label, std::unique_ptr<Message> message)
    : Control("", label, std::move(message),
              ViewFlag::will_draw | ViewFlag::navigable) {}

void CheckBox::draw(look::DrawContext& context) {
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));

  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags = look_state();
  if (outlined_) {
    flags |= look::ControlState::clicked;
  }
  if (hover_) {
    flags |= look::ControlState::hover;
  }

  const gfx::Rect check_box_rect(check_box_frame());
  gfx::Rect rect(check_box_rect);
  look.draw_check_box(context, rect, base, flags);

  // Haiku: checkBoxRect.right + 1 + spacing, with an inclusive right
  gfx::Rect label_rect = bounds();
  label_rect.x0 = check_box_rect.x1 + look.default_label_spacing(context.text);

  prepare_icon(context.scale);
  const gfx::Bitmap* icon = icon_bitmap(IconState::inactive, !is_enabled());
  const layout::Alignment alignment{
      .horizontal = layout::HorizontalAlignment::left,
      .vertical = layout::VerticalAlignment::middle};
  look.draw_label(context, label(), icon != nullptr ? icon->image() : 0,
                  label_rect, base, flags, alignment);
}

void CheckBox::message_received(Message* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts); a check box
  // made with a frame takes the height its constructor would give it now
  // (18.7)
  if (message->what == msg_look_changed && frame_height_.has_value()) {
    const float height = std::max(*frame_height_, minimum_height());
    if (bounds().height() != height) {
      resize_to(bounds().width(), height);
    }
  }
  Control::message_received(message);
}

void CheckBox::key_down(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    if (!is_enabled()) {
      return;
    }

    set_value(next_state());
    (void)invoke();
  } else {
    // skip the Control implementation
    View::key_down(bytes);  // NOLINT(bugprone-parent-virtual-call): past
                            // Control, as in Haiku
  }
}

void CheckBox::mouse_down(gfx::Point /* where*/) {
  if (!is_enabled()) {
    return;
  }

  outlined_ = true;

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  invalidate();
  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
}

void CheckBox::mouse_up(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  set_tracking(false);
  outlined_ = false;
  invalidate();
  if (details::press_holds(*this, where)) {
    set_value(next_state());
    (void)invoke();
  }
}

void CheckBox::mouse_moved(gfx::Point where, MouseTransit transit,
                           const Message* /* dragged*/) {
  details::follow_hover(*this, bounds(), where, transit, hover_);
  if (!is_tracking()) {
    return;
  }

  details::follow_press(*this, where, outlined_);
}

void CheckBox::cancel_press() { outlined_ = false; }

void CheckBox::get_preferred_size(float* width, float* height) {
  validate_preferred_size();

  if (width != nullptr) {
    *width = preferred_size_.w;
  }

  if (height != nullptr) {
    *height = preferred_size_.h;
  }
}

gfx::Size CheckBox::min_size() {
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           validate_preferred_size());
}

gfx::Size CheckBox::max_size() {
  return layout::LayoutUtils::compose_size(explicit_max_size(),
                                           validate_preferred_size());
}

gfx::Size CheckBox::preferred_size() {
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           validate_preferred_size());
}

layout::Alignment CheckBox::layout_alignment() {
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(),
      layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                        .vertical = layout::VerticalAlignment::middle});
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
    invalidate();
  }
}

bool CheckBox::is_partial_state_to_off() const { return partial_to_off_; }

void CheckBox::set_partial_state_to_off(bool partial_to_off) {
  partial_to_off_ = partial_to_off;
}

void CheckBox::layout_invalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  preferred_size_ = layout::unset_size;
}

gfx::Rect CheckBox::check_box_frame(const text::FontHeight& font_height) const {
  // NewGUI: the look may set the side of the box and keep room around it
  // for the focus ring (18.14); Haiku's size mirrors the room (left and
  // top) to the right and bottom
  const look::Insets room =
      look().mark_focus_insets(text::TextSystem::get_default());
  const float left =
      std::isfinite(room.left) ? std::max(0.0F, room.left) : 0.0F;
  const float top = std::isfinite(room.top) ? std::max(2.0F, room.top) : 2.0F;
  if (const std::optional<float> side = look().control_height(
          look::ControlKind::check_box, text::TextSystem::get_default())) {
    return {left, top, left + *side, top + *side};
  }
  // Haiku's BRect(0, 2, ceilf(3 + ascent), ceilf(5 + ascent)), inclusive
  return {left, top, left + std::ceil(3.0F + font_height.ascent) + 1,
          top - 2.0F + std::ceil(5.0F + font_height.ascent) + 1};
}

gfx::Rect CheckBox::check_box_frame() const {
  return check_box_frame(
      details::ViewText::height(own_font(), text::TextSystem::get_default()));
}

gfx::Size CheckBox::validate_preferred_size() {
  if (!layout::LayoutUtils::is_set(preferred_size_.w)) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const text::FontHeight font_height =
        details::ViewText::height(own_font(), text);

    // Haiku: rect.right + rect.left and rect.bottom + rect.top of its
    // inclusive box frame
    const gfx::Rect rect(check_box_frame(font_height));
    float width = (rect.x1 - 1) + rect.x0;
    float height = (rect.y1 - 1) + rect.y0;

    const gfx::Bitmap* icon = icon_bitmap(IconState::inactive);
    if (icon != nullptr) {
      width += look().default_label_spacing(text) + icon->logical_size().w;
      // Haiku: the icon's inclusive height
      height = std::max(height, icon->logical_size().h - 1);
    }

    if (!label().empty()) {
      width += look().default_label_spacing(text) +
               std::ceil(details::ViewText::width(own_font(), text, label()));
      height = std::max(
          height, std::ceil(6.0F + font_height.ascent + font_height.descent));
    }

    // NewGUI: pixel counts
    preferred_size_ = {width + 1, height + 1};

    reset_layout_invalidation();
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

void CheckBox::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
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
                                              IconFlags flags) {
  return Control::set_icon(bitmap, flags | IconFlag::create_disabled);
}

std::expected<void, Error> CheckBox::set_icon(const gfx::Icon& icon,
                                              IconFlags flags) {
  return Control::set_icon(icon, flags | IconFlag::create_disabled);
}

}  // namespace ngui::widgets
