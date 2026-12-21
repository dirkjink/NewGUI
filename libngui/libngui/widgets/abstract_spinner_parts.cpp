/*
 * Copyright 2004 DarkWyrm <darkwyrm@earthlink.net>
 * Copyright 2013 FeemanLou
 * Copyright 2014-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractSpinner.cpp (commit
 * b1d497bb69), the part of AbstractSpinner that handles its buttons and its
 * text field: the members of AbstractSpinner::Button and AbstractSpinner::Field
 * (Haiku's SpinnerButton and SpinnerTextView), declared in
 * private/abstract_spinner_parts.hpp.
 *
 * The rest of the class is in abstract_spinner.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      DarkWyrm, darkwyrm@earthlink.net
 *      FeemanLou
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/private/abstract_spinner_parts.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// A button's repetition while it stays pressed (Haiku: 'rept' every 200 ms;
// a toolkit code here, Message::is_system()).
constexpr std::uint32_t msg_repeat = four_char_code("_SPR");
constexpr Clock::Time repeat_rate = std::chrono::milliseconds(200);

}  // namespace

AbstractSpinner::Button::Button(gfx::Rect frame, std::string_view name,
                                details::SpinnerDirection direction)
    : View(frame, name,
           ResizingMode{.horizontal = HorizontalFollow::right,
                        .vertical = VerticalFollow::top},
           ViewFlag::will_draw),
      spinner_direction_(direction) {}

void AbstractSpinner::Button::attached_to_window() {
  parent_ = dynamic_cast<AbstractSpinner*>(parent());
  adopt_system_colors();
  View::attached_to_window();
}

void AbstractSpinner::Button::detached_from_window() {
  parent_ = nullptr;
  repeater_.reset();
  View::detached_from_window();
}

void AbstractSpinner::Button::draw(look::DrawContext& context) {
  gfx::Rect rect(bounds());
  if (rect.is_empty()) {
    return;
  }

  // NewGUI: a look's stepper, up above down (18.14)
  const look::ControlLook& stepper_look = look();
  if (stepper_look.has_stepper()) {
    draw_stepper(context, rect, stepper_look);
    return;
  }

  float frame_tint = is_enabled_ ? look::darken1_tint : look::no_tint;

  float fg_tint = 0.0F;
  if (!is_enabled_) {
    fg_tint = look::darken1_tint;
  } else if (is_mouse_down_) {
    fg_tint = look::darken_max_tint;
  } else {
    fg_tint = 1.777F;  // 216 --> 48.2 (48)
  }

  float bg_tint = 0.0F;
  if (is_enabled_ && is_mouse_over_) {
    bg_tint = look::darken1_tint;
  } else {
    bg_tint = look::no_tint;
  }

  const gfx::Color bg_color = view_color().value_or(
      context.palette.get(look::ColorRole::control_background));
  if (bg_color.r + bg_color.g + bg_color.b <= 128.0F / 255 * 3) {
    // if dark background make the tint lighter
    frame_tint = 2.0F - frame_tint;
    fg_tint = 2.0F - fg_tint;
    bg_tint = 2.0F - bg_tint;
  }

  look::BorderFlags borders = look::Border::top | look::Border::bottom;
  if (spinner_direction_ == details::SpinnerDirection::increment) {
    borders |= look::Border::right;
  } else {
    borders |= look::Border::left;
  }

  look::ControlStateFlags flags;
  if (is_mouse_down_) {
    flags |= look::ControlState::activated;
  }
  if (!is_enabled_) {
    flags |= look::ControlState::disabled;
  }

  // set buttons flags for control look
  flags |= look::ControlState::is_control;

  // draw the button
  const look::ControlLook& look = this->look();
  look.draw_button_frame(context, rect, look::tint_color(bg_color, frame_tint),
                         bg_color, flags, borders);
  look.draw_button_background(
      context, rect, look::tint_color(bg_color, bg_tint), flags, borders);

  const SpinnerButtonStyle style = parent_ != nullptr
                                       ? parent_->button_style()
                                       : SpinnerButtonStyle::plus_minus;
  switch (style) {
    case SpinnerButtonStyle::horizontal_arrows: {
      const look::ArrowDirection arrow_direction =
          spinner_direction_ == details::SpinnerDirection::increment
              ? look::ArrowDirection::right
              : look::ArrowDirection::left;

      rect.inset_by(0.0F, 1.0F);
      look.draw_arrow_shape(context, rect, bg_color, arrow_direction, {},
                            fg_tint);
      break;
    }

    case SpinnerButtonStyle::vertical_arrows: {
      const look::ArrowDirection arrow_direction =
          spinner_direction_ == details::SpinnerDirection::increment
              ? look::ArrowDirection::up
              : look::ArrowDirection::down;

      rect.inset_by(0.0F, 1.0F);
      look.draw_arrow_shape(context, rect, bg_color, arrow_direction, {},
                            fg_tint);
      break;
    }

    default:
    case SpinnerButtonStyle::plus_minus:
      draw_plus_minus(context, rect);
  }
}

void AbstractSpinner::Button::adopt_system_colors() {
  set_view_color(look::ColorRole::control_background);
}

void AbstractSpinner::Button::mouse_down(gfx::Point where) {
  View::mouse_down(where);

  if (is_enabled_ && parent_ != nullptr) {
    is_mouse_down_ = true;
    invalidate();
    set_mouse_event_mask(EventMask::pointer);
    repeater_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_repeat), repeat_rate);
    // The step last, and nothing of the button after it: the spinner's
    // value_changed() may remove the spinner from its parent and destroy
    // it, and this button with it.
    spinner_direction_ == details::SpinnerDirection::increment
        ? parent_->increment()
        : parent_->decrement();
  }
}

void AbstractSpinner::Button::mouse_moved(gfx::Point where,
                                          MouseTransit transit,
                                          const Message* message) {
  switch (transit) {
    case MouseTransit::entered:
    case MouseTransit::inside: {
      // NewGUI: the buttons of the message being handled (Haiku:
      // mouse())
      MouseButtons buttons;
      if (window() != nullptr && window()->current_message() != nullptr) {
        buttons = mouse_buttons_of(*window()->current_message());
      }
      const bool over = bounds().contains(where) && buttons.is_empty();
      if (over != is_mouse_over_) {
        is_mouse_over_ = over;
        invalidate();
      }
      break;
    }

    case MouseTransit::exited:
    case MouseTransit::outside:
      is_mouse_over_ = false;
      mouse_up({bounds().x0, bounds().y0});
      break;
  }

  View::mouse_moved(where, transit, message);
}

void AbstractSpinner::Button::mouse_up(gfx::Point where) {
  is_mouse_down_ = false;
  repeater_.reset();
  invalidate();

  View::mouse_up(where);
}

void AbstractSpinner::Button::message_received(Message* message) {
  switch (message->what) {
    case msg_repeat: {
      // the step last, as in mouse_down()
      if (is_mouse_down_ && repeater_ != nullptr && parent_ != nullptr) {
        spinner_direction_ == details::SpinnerDirection::increment
            ? parent_->increment()
            : parent_->decrement();
      }

      break;
    }

    default:
      View::message_received(message);
  }
}

bool AbstractSpinner::Button::is_enabled() const { return is_enabled_; }

void AbstractSpinner::Button::set_enabled(bool enable) { is_enabled_ = enable; }

void AbstractSpinner::Button::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  // NewGUI: the spinner offers the steps; its buttons are not exposed
  View::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

void AbstractSpinner::Button::draw_stepper(
    look::DrawContext& context, gfx::Rect& rect,
    const look::ControlLook& stepper_look) {
  look::ControlStateFlags flags = look::ControlState::is_control;
  if (is_mouse_down_) {
    flags |= look::ControlState::activated;
  }
  if (!is_enabled_) {
    flags |= look::ControlState::disabled;
  }
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::control_background));
  stepper_look.draw_stepper_button(
      context, rect, base, flags,
      spinner_direction_ == details::SpinnerDirection::increment
          ? look::ArrowDirection::up
          : look::ArrowDirection::down);
}

void AbstractSpinner::Button::draw_plus_minus(look::DrawContext& context,
                                              gfx::Rect rect) const {
  // NewGUI: the plain font's size; the lines in the control
  // text color (Haiku's high color)
  const float inset = std::floor(text::Font::plain().size() / 4);
  rect.inset_by(inset, inset);
  // Haiku's inclusive width and height: one less
  if (static_cast<int>(rect.width() - 1) % 2 != 0) {
    rect.x1 -= 1;
  }
  if (static_cast<int>(rect.height() - 1) % 2 != 0) {
    rect.y1 -= 1;
  }

  // draw the +/-
  const gfx::Paint paint{
      .color = context.palette.get(look::ColorRole::control_text)};
  const float half_height = std::floor((rect.height() - 1) / 2);
  context.canvas.fill_rect(
      {rect.x0, rect.y0 + half_height, rect.x1, rect.y0 + half_height + 1},
      paint);
  if (spinner_direction_ == details::SpinnerDirection::increment) {
    const float half_width = std::floor((rect.width() - 1) / 2);
    context.canvas.fill_rect({rect.x0 + half_width, rect.y0 + 1,
                              rect.x0 + half_width + 1, rect.y1 - 1},
                             paint);
  }
}

AbstractSpinner::Field::Field(gfx::Rect rect, gfx::Rect text_rect)
    : TextView(rect, "textview", text_rect, follow_all,
               ViewFlag::will_draw | ViewFlag::navigable) {
  make_resizable(true);
}

void AbstractSpinner::Field::attached_to_window() {
  parent_ = dynamic_cast<AbstractSpinner*>(parent());
  TextView::attached_to_window();
}

void AbstractSpinner::Field::detached_from_window() {
  parent_ = nullptr;
  TextView::detached_from_window();
}

void AbstractSpinner::Field::key_down(std::string_view bytes) {
  if (parent_ == nullptr || bytes.empty()) {
    TextView::key_down(bytes);
    return;
  }

  // NewGUI: while an input method composes, Enter, Space, Tab and the
  // arrows are its keys, as in a text field: a step would replace the
  // text under the composition, and Enter would take a number that is
  // not entered yet.
  if (is_composing()) {
    TextView::key_down(bytes);
    return;
  }

  // NewGUI: the modifiers of the message being handled (Haiku:
  // modifiers())
  ModifierFlags modifiers;
  if (window() != nullptr && window()->current_message() != nullptr) {
    modifiers = modifiers_of(*window()->current_message());
  }
  const bool control = modifiers.has(Modifier::control);

  // Every case ends with its call: a step or the text may change the
  // value, and the spinner's value_changed() may remove the spinner from
  // its parent and destroy it, and this field with it.
  switch (bytes[0]) {
    case keys::enter:
    case keys::space:
      parent_->set_value_from_text();
      break;

    case keys::tab:
      parent_->key_down(bytes);
      break;

    case keys::left_arrow:
      if (parent_->button_style() == SpinnerButtonStyle::horizontal_arrows &&
          control) {
        // need to hold down control, otherwise can't move cursor
        parent_->decrement();
      } else {
        TextView::key_down(bytes);
      }
      break;

    case keys::up_arrow:
      if (parent_->button_style() != SpinnerButtonStyle::horizontal_arrows) {
        parent_->increment();
      } else {
        TextView::key_down(bytes);
      }
      break;

    case keys::right_arrow:
      if (parent_->button_style() == SpinnerButtonStyle::horizontal_arrows &&
          control) {
        // need to hold down control, otherwise can't move cursor
        parent_->increment();
      } else {
        TextView::key_down(bytes);
      }
      break;

    case keys::down_arrow:
      if (parent_->button_style() != SpinnerButtonStyle::horizontal_arrows) {
        parent_->decrement();
      } else {
        TextView::key_down(bytes);
      }
      break;

    default:
      TextView::key_down(bytes);
      break;
  }
}

void AbstractSpinner::Field::make_focus(bool focus) {
  TextView::make_focus(focus);

  if (parent_ == nullptr) {
    return;
  }

  // NewGUI: the frame with the focus is the spinner's
  parent_->invalidate();

  if (focus) {
    select_all();
  } else {
    // The text last, and nothing of the field after it: it may change
    // the value, and the spinner's value_changed() may remove the
    // spinner from its parent and destroy it, and this field with it.
    parent_->set_value_from_text();
  }
}

void AbstractSpinner::Field::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  // NewGUI: the spinner is the node, with the text as its value
  TextView::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui::widgets
