/*
 * Copyright 2001-2013, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/PictureButton.cpp (commit b1d497bb69)
 *
 * Authors (Haiku):
 *      Graham MacDonald (macdonag@btopenworld.com)
 */
#include <libngui/widgets/picture_button.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/private/press.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <memory>
#include <string_view>
#include <utility>

namespace ngui::widgets {

PictureButton::PictureButton(gfx::Rect frame, std::string_view name,
                             gfx::Picture off, gfx::Picture on,
                             std::unique_ptr<Message> message,
                             PictureButtonBehavior behavior,
                             ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, "", std::move(message), resizing_mode, flags),
      enabled_off_(std::move(off)),
      enabled_on_(std::move(on)),
      behavior_(behavior) {}

PictureButton::PictureButton(std::string_view name, gfx::Picture off,
                             gfx::Picture on, std::unique_ptr<Message> message,
                             PictureButtonBehavior behavior, ViewFlags flags)
    : Control(name, "", std::move(message), flags),
      enabled_off_(std::move(off)),
      enabled_on_(std::move(on)),
      behavior_(behavior) {}

void PictureButton::draw(look::DrawContext& context) {
  if (const gfx::Picture* picture = picture_now(); picture != nullptr) {
    picture->draw(context.canvas);
  }

  if (is_focus() && window() != nullptr && window()->is_active()) {
    context.canvas.stroke_rect(
        bounds(), gfx::Paint{.color = context.palette.get(
                                 look::ColorRole::keyboard_navigation)});
  }
}

void PictureButton::key_down(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    // NewGUI: a disabled button ignores them
    if (!is_enabled()) {
      return;
    }
    if (behavior_ == PictureButtonBehavior::one_state) {
      // NewGUI: Haiku waited 50 ms in between; the window thread does
      // not wait
      set_value(control_on);
      set_value(control_off);
    } else {
      set_value(value() == control_on ? control_off : control_on);
    }
    (void)invoke();
    return;
  }

  Control::key_down(bytes);
}

void PictureButton::mouse_down(gfx::Point where) {
  if (!is_enabled()) {
    Control::mouse_down(where);
    return;
  }

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  set_mouse_event_mask(EventMask::pointer);

  value_before_ = value();
  if (behavior_ == PictureButtonBehavior::one_state) {
    value_pressed_ = control_on;
  } else {
    value_pressed_ = value() == control_on ? control_off : control_on;
  }
  set_value(value_pressed_);
  set_tracking(true);
}

void PictureButton::mouse_up(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  // NewGUI: the press ends also for a button that was disabled meanwhile,
  // without a click: as a press that ended outside (Haiku ignored the
  // release, and the press went on when the button was enabled again)
  set_tracking(false);
  if (details::press_holds(*this, where)) {
    // NewGUI: Haiku waited 75 ms before a one-state button went off
    if (behavior_ == PictureButtonBehavior::one_state) {
      set_value(control_off);
    }
    (void)invoke();
  } else {
    // NewGUI: a press ended outside changes nothing
    set_value(value_before_);
  }
}

void PictureButton::mouse_moved(gfx::Point where, MouseTransit transit,
                                const Message* drag_message) {
  if (!is_tracking()) {
    Control::mouse_moved(where, transit, drag_message);
    return;
  }
  // NewGUI: the value from before the press outside (Haiku: off), the
  // press's over it (Haiku: on); by the position, as CheckBox does
  set_value(details::press_holds(*this, where) ? value_pressed_
                                               : value_before_);
}

void PictureButton::cancel_press() { set_value(value_before_); }

void PictureButton::get_preferred_size(float* width, float* height) {
  float preferred_width = 0;
  float preferred_height = 0;
  for (const gfx::Picture* picture : {&enabled_off_, &enabled_on_}) {
    const gfx::Rect bounds = picture->bounds();
    preferred_width = std::max(preferred_width, bounds.x1);
    preferred_height = std::max(preferred_height, bounds.y1);
  }
  if (width != nullptr) {
    *width = preferred_width;
  }
  if (height != nullptr) {
    *height = preferred_height;
  }
}

void PictureButton::set_enabled_on(const gfx::Picture& picture) {
  enabled_on_ = picture;
  invalidate();
}

void PictureButton::set_enabled_off(const gfx::Picture& picture) {
  enabled_off_ = picture;
  invalidate();
}

void PictureButton::set_disabled_on(const gfx::Picture& picture) {
  disabled_on_ = picture;
  invalidate();
}

void PictureButton::set_disabled_off(const gfx::Picture& picture) {
  disabled_off_ = picture;
  invalidate();
}

const gfx::Picture* PictureButton::enabled_on() const { return &enabled_on_; }

const gfx::Picture* PictureButton::enabled_off() const { return &enabled_off_; }

const gfx::Picture* PictureButton::disabled_on() const {
  return disabled_on_.has_value() ? &*disabled_on_ : nullptr;
}

const gfx::Picture* PictureButton::disabled_off() const {
  return disabled_off_.has_value() ? &*disabled_off_ : nullptr;
}

void PictureButton::set_behavior(PictureButtonBehavior behavior) {
  behavior_ = behavior;
}

PictureButtonBehavior PictureButton::behavior() const { return behavior_; }

void PictureButton::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  if (behavior_ == PictureButtonBehavior::two_state) {
    info->role = accessibility::AccessibleRole::toggle_button;
    if (value() == control_on) {
      info->states |= accessibility::AccessibleState::checked;
    }
  } else {
    info->role = accessibility::AccessibleRole::button;
  }
}

const gfx::Picture* PictureButton::picture_now() const {
  const bool on = value() == control_on;
  if (is_enabled()) {
    return on ? enabled_on() : enabled_off();
  }
  return on ? disabled_on() : disabled_off();
}

}  // namespace ngui::widgets
