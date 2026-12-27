// SPDX-FileCopyrightText: 2004 DarkWyrm <darkwyrm@earthlink.net>
// SPDX-FileCopyrightText: 2013 FeemanLou
// SPDX-FileCopyrightText: 2014-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/AbstractSpinner.cpp (commit
// b1d497bb69), the part of AbstractSpinner that handles its buttons and its
// text field: the members of AbstractSpinner::Button and AbstractSpinner::Field
// (Haiku's SpinnerButton and SpinnerTextView), declared in
// private/abstract_spinner_parts.hpp.
//
// The rest of the class is in abstract_spinner.cpp, whose header lists the
// changes to the original; each is marked with "NewGUI:" in the code.

#include <libngui/widgets/private/abstract_spinner_parts.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/private/window_focus.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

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
  // the press ends: no release comes to a view that left its window
  end_press();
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
    // NewGUI: the arrows get the disabled state, too, for the looks that
    // ignore the tint (Be). The others then draw a third of the tint's
    // distance to no_tint: with three times that of Haiku's darken1_tint
    // their arrows stay as they are.
    fg_tint = (3 * look::darken1_tint) - (2 * look::no_tint);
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
  if (is_inside_) {
    borders.clear(look::Border::left);
    draw_inner_background(context, rect, flags, borders);
  } else {
    look.draw_button_frame(context, rect,
                           look::tint_color(bg_color, frame_tint), bg_color,
                           flags, borders);
    look.draw_button_background(
        context, rect, look::tint_color(bg_color, bg_tint), flags, borders);
  }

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
      look.draw_arrow_shape(context, rect, bg_color, arrow_direction, flags,
                            fg_tint);
      break;
    }

    case SpinnerButtonStyle::vertical_arrows: {
      const look::ArrowDirection arrow_direction =
          spinner_direction_ == details::SpinnerDirection::increment
              ? look::ArrowDirection::up
              : look::ArrowDirection::down;

      rect.inset_by(0.0F, 1.0F);
      look.draw_arrow_shape(context, rect, bg_color, arrow_direction, flags,
                            fg_tint);
      break;
    }

    default:
    case SpinnerButtonStyle::plus_minus:
      draw_plus_minus(context, rect);
  }
}

void AbstractSpinner::Button::adopt_system_colors() {
  if (is_inside_) {
    set_view_color(std::nullopt);
  } else {
    set_view_color(look::ColorRole::control_background);
  }
}

void AbstractSpinner::Button::set_inside(bool inside) {
  if (is_inside_ != inside) {
    is_inside_ = inside;
    adopt_system_colors();
    invalidate();
  }
}

void AbstractSpinner::Button::draw_inner_background(
    look::DrawContext& context, gfx::Rect& rect, look::ControlStateFlags flags,
    look::BorderFlags borders) {
  if (is_mouse_over_) {
    flags |= look::ControlState::hover;
  }
  if (parent_ != nullptr && details::has_active_focus(*parent_->text_view())) {
    flags |= look::ControlState::focused;
  }
  look().draw_spinner_button(
      context, rect, context.palette.get(look::ColorRole::control_background),
      flags, borders);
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
      const MouseButtons buttons = ngui::details::current_mouse_buttons(*this);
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
  end_press();
  invalidate();

  View::mouse_up(where);
}

void AbstractSpinner::Button::end_press() {
  is_mouse_down_ = false;
  repeater_.reset();
}

void AbstractSpinner::Button::window_activated(bool active) {
  View::window_activated(active);
  // NewGUI: as ScrollBar's: whether the release still arrives in an inactive
  // window is up to the platform
  if (!active && is_mouse_down_) {
    end_press();
    invalidate();
  }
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

void AbstractSpinner::Button::set_enabled(bool enable) {
  is_enabled_ = enable;
  // NewGUI: a held button stops stepping (Haiku's went on to the release)
  if (!enable) {
    end_press();
  }
}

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
  // NewGUI: a look with a wide frame (Be) leaves so little of a low button
  // that Haiku's inset would shorten the bars to a dot or to nothing. They
  // are then as long as the inset is wide on both sides and one pixel for
  // the other bar, or as the button has room for, around its middle.
  const float shortest = (2 * inset) + 1;
  if (rect.width() - (2 * inset) < shortest) {
    const float room = std::floor(std::min(rect.width(), rect.height()));
    // an odd length, so that the bars cross in their middle
    const float half = std::floor((std::min(shortest, room) - 1) / 2);
    if (half < 0) {
      return;
    }
    const float middle_x = rect.x0 + std::floor((rect.width() - 1) / 2);
    const float middle_y = rect.y0 + std::floor((rect.height() - 1) / 2);
    // the upright bar is drawn a pixel shorter at both ends
    rect = {middle_x - half, middle_y - half - 1, middle_x + half + 1,
            middle_y + half + 2};
  } else {
    rect.inset_by(inset, inset);
  }
  // Haiku's inclusive width and height: one less. Whether they are odd is
  // asked in float: an int does not hold every size a view may have.
  if (std::fmod(std::trunc(rect.width() - 1), 2.0F) != 0.0F) {
    rect.x1 -= 1;
  }
  if (std::fmod(std::trunc(rect.height() - 1), 2.0F) != 0.0F) {
    rect.y1 -= 1;
  }

  // draw the +/-
  // NewGUI: gray while the button is disabled, like the spinner's text and
  // the arrows of the other styles (Haiku: in the high color all the same)
  gfx::Color color = context.palette.get(look::ColorRole::control_text);
  if (!is_enabled_) {
    color = look::details::disable_color(
        color, view_color().value_or(
                   context.palette.get(look::ColorRole::control_background)));
  }
  const gfx::Paint paint{.color = color};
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

namespace {

// The step that \a key means in the field of a spinner with \a style; none for
// the keys of the text.
std::optional<details::SpinnerDirection> step_of(char key,
                                                 SpinnerButtonStyle style,
                                                 bool control) {
  if (style == SpinnerButtonStyle::horizontal_arrows) {
    // need to hold down control, otherwise can't move cursor
    if (key == keys::left_arrow && control) {
      return details::SpinnerDirection::decrement;
    }
    if (key == keys::right_arrow && control) {
      return details::SpinnerDirection::increment;
    }
    return std::nullopt;
  }
  if (key == keys::up_arrow) {
    return details::SpinnerDirection::increment;
  }
  if (key == keys::down_arrow) {
    return details::SpinnerDirection::decrement;
  }
  return std::nullopt;
}

}  // namespace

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
  const ModifierFlags modifiers = ngui::details::current_modifiers(*this);
  const bool control = modifiers.has(Modifier::control);

  // Every case ends with its call: a step or the text may change the
  // value, and the spinner's value_changed() may remove the spinner from
  // its parent and destroy it, and this field with it.
  if (const auto step = step_of(bytes[0], parent_->button_style(), control);
      step.has_value()) {
    // NewGUI: a disabled spinner does not step (Haiku's did); the arrows that
    // step do nothing then
    if (!parent_->is_enabled()) {
      return;
    }
    if (*step == details::SpinnerDirection::increment) {
      parent_->increment();
    } else {
      parent_->decrement();
    }
    return;
  }

  switch (bytes[0]) {
    case keys::enter:
    case keys::space:
      parent_->set_value_from_text();
      break;

    case keys::tab:
      parent_->key_down(bytes);
      break;

    default:
      TextView::key_down(bytes);
      break;
  }
}

void AbstractSpinner::Field::make_focus(bool focus) {
  // the hook of the view that had the focus may destroy this one or take it
  // out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  TextView::make_focus(focus);

  if (watch.left_window() || parent_ == nullptr) {
    return;
  }

  // NewGUI: the frame with the focus is the spinner's
  parent_->invalidate();
  parent_->invalidate_inner_buttons();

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
