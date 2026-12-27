// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Switch has no Haiku original; it follows CheckBox (check_box.cpp) in its
// handling of the mouse and the keyboard.

#include <libngui/widgets/switch.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/color.hpp>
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

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

namespace ngui::widgets {

Switch::Switch(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, ResizingMode resizing_mode,
               ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags) {}

Switch::Switch(std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, ViewFlags flags)
    : Control(name, label, std::move(message),
              flags | ViewFlag::will_draw | ViewFlag::navigable) {}

Switch::Switch(std::string_view label, std::unique_ptr<Message> message)
    : Control("", label, std::move(message),
              ViewFlag::will_draw | ViewFlag::navigable) {}

void Switch::draw(look::DrawContext& context) {
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));

  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags = look_state();
  if (pressed_) {
    flags |= look::ControlState::clicked;
  }
  if (hover_) {
    flags |= look::ControlState::hover;
  }

  const gfx::Rect switch_frame = this->switch_frame();
  gfx::Rect rect = switch_frame;
  look.draw_switch(context, rect, base, flags);

  if (label().empty()) {
    return;
  }
  gfx::Rect label_rect = bounds();
  label_rect.x0 = switch_frame.x1 + look.default_label_spacing(context.text);
  const layout::Alignment alignment{
      .horizontal = layout::HorizontalAlignment::left,
      .vertical = layout::VerticalAlignment::middle};
  look.draw_label(context, label(), label_rect, base, flags, alignment);
}

void Switch::key_down(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    if (is_enabled()) {
      toggle();
    }
  } else {
    // skip the Control implementation, as CheckBox does
    View::key_down(bytes);  // NOLINT(bugprone-parent-virtual-call): past
                            // Control, as CheckBox
  }
}

void Switch::mouse_down(gfx::Point /* where*/) {
  if (!is_enabled()) {
    return;
  }
  pressed_ = true;
  invalidate();
  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
}

void Switch::mouse_up(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }
  set_tracking(false);
  pressed_ = false;
  invalidate();
  if (details::press_holds(*this, where)) {
    toggle();
  }
}

void Switch::mouse_moved(gfx::Point where, MouseTransit transit,
                         const Message* /* dragged*/) {
  details::follow_hover(*this, bounds(), where, transit, hover_);
  if (!is_tracking()) {
    return;
  }
  details::follow_press(*this, where, pressed_);
}

void Switch::cancel_press() { pressed_ = false; }

void Switch::attached_to_window() {
  Control::attached_to_window();
  // the window's look may size it otherwise (18.14, L18)
  invalidate_layout();
}

void Switch::get_preferred_size(float* width, float* height) {
  const gfx::Size size = validate_preferred_size();
  if (width != nullptr) {
    *width = size.w;
  }
  if (height != nullptr) {
    *height = size.h;
  }
}

gfx::Size Switch::min_size() {
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           validate_preferred_size());
}

gfx::Size Switch::max_size() {
  return layout::LayoutUtils::compose_size(explicit_max_size(),
                                           validate_preferred_size());
}

gfx::Size Switch::preferred_size() {
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           validate_preferred_size());
}

layout::Alignment Switch::layout_alignment() {
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(),
      layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                        .vertical = layout::VerticalAlignment::middle});
}

void Switch::set_value(std::int32_t value) {
  value = value == control_off ? control_off : control_on;
  if (value != this->value()) {
    Control::set_value_no_update(value);
    invalidate();
  }
}

void Switch::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::toggle_switch;
  if (value() == control_on) {
    info->states |= accessibility::AccessibleState::checked;
  }
}

void Switch::layout_invalidated(bool /* descendants*/) {
  preferred_size_ = layout::unset_size;
}

// The switch's own part: the look's size at the left, vertically in the
// middle.
gfx::Rect Switch::switch_frame() const {
  const gfx::Size size = look().switch_size(text::TextSystem::get_default());
  const gfx::Rect bounds = this->bounds();
  const float top = std::floor((bounds.y0 + bounds.y1 - size.h) / 2);
  return {bounds.x0, top, bounds.x0 + size.w, top + size.h};
}

gfx::Size Switch::validate_preferred_size() {
  if (!layout::LayoutUtils::is_set(preferred_size_.w)) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const gfx::Size size = look().switch_size(text);
    float width = size.w;
    float height = size.h;
    if (!label().empty()) {
      const text::FontHeight font_height =
          details::ViewText::height(own_font(), text);
      width += look().default_label_spacing(text) +
               std::ceil(details::ViewText::width(own_font(), text, label()));
      height =
          std::max(height, std::ceil(font_height.ascent + font_height.descent));
    }
    preferred_size_ = {width, height};
    reset_layout_invalidation();
  }
  return preferred_size_;
}

void Switch::toggle() {
  set_value(value() == control_on ? control_off : control_on);
  (void)invoke();
}

}  // namespace ngui::widgets
