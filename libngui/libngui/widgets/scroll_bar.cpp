/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ScrollBar.cpp (commit b1d497bb69),
 * without archiving, scripting and B_VALUE_CHANGED. NewGUI:
 * - The geometry (thumb frame, buttons, values for points) is Haiku's,
 *   computed with inclusive rectangles (compat::Rect) and converted for
 *   the look and the public interface, so the same pixels are hit.
 * - The repeat of a held button is a MessageRunner that sends msg_repeat
 *   every 25 ms; the scroll bar starts repeating 300 ms after the press,
 *   as Haiku's repeater thread (snooze_until(), snooze(25000)).
 * - The modifiers and buttons come from the window's current message
 *   (Haiku: modifiers(), the "buttons" field).
 * - Sizes are pixel counts; ControlLook::scroll_bar_width() is Haiku's
 *   GetScrollBarWidth() (14 with the plain font at 12), the size of an
 *   inclusive rectangle and so one less than the pixels the bar takes (15).
 * - A look may leave out the arrow buttons
 * (ControlLook::has_scroll_bar_arrows(), specification 18.13); the thumb then
 * moves along the whole bar.
 * - Over the content (ControlLook::scroll_bars_overlay(),
 * ScrollBarInfo::style, specification 18.15) only the thumb is drawn, while
 * the bar scrolls or the mouse is on it and for a moment after, fading out.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Stefano Ceccherini, burton666@libero.it
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Marc Flerackers, mflerackers@androme.be
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/scroll_bar.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <utility>

namespace ngui::widgets {

using compat::from_rect;
using compat::Point;
using compat::Rect;
using namespace std::chrono_literals;

namespace {

// The range set_range() and the constructors keep: 0 to 0 for a reversed or
// not finite pair, else rounded to whole pixels.
std::pair<float, float> normalized_range(float min, float max) {
  if (min > max || std::isnan(min) || std::isnan(max) || std::isinf(min) ||
      std::isinf(max)) {
    return {0.0F, 0.0F};
  }
  return {std::round(min), std::round(max)};
}

constexpr std::int32_t maximum_knob_size = 50;
constexpr std::int32_t minimum_knob_size = 9;

// Quick constants for determining which arrow is down and are defined with
// respect to double arrow mode. arrow1 and arrow4 refer to the outer pair of
// arrows and arrow2 and arrow3 refer to the inner ones. arrow1 points left/up
// and arrow4 points right/down.
constexpr std::int32_t arrow1 = 0;
constexpr std::int32_t arrow2 = 1;
constexpr std::int32_t arrow3 = 2;
constexpr std::int32_t arrow4 = 3;
constexpr std::int32_t thumb_button = 4;
constexpr std::int32_t noarrow = -1;

// B_V_SCROLL_BAR_WIDTH, B_H_SCROLL_BAR_HEIGHT (Haiku's sizes)
constexpr float v_scroll_bar_width = 14.0F;
constexpr float h_scroll_bar_height = 14.0F;

constexpr Clock::Time repeat_delay = 300ms;
constexpr Clock::Time repeat_interval = 25ms;

// NewGUI: an overlay scroll bar (18.15) stays shown this long after it
// scrolled or the mouse left it, then fades out in steps over this time.
constexpr Clock::Time overlay_shown = 1000ms;
constexpr Clock::Time overlay_fade = 250ms;
constexpr Clock::Time overlay_fade_step = 40ms;

// NewGUI: the tick of the repeater.
constexpr std::uint32_t msg_repeat = four_char_code("_SBR");

// B_SECONDARY_MOUSE_BUTTON
constexpr std::int32_t secondary_mouse_button = 2;

std::mutex& scroll_bar_info_lock() {
  static std::mutex value;
  return value;
}
ScrollBarInfo& shared_scroll_bar_info() {
  static ScrollBarInfo value;
  return value;
}

Rect to_brect(const gfx::Rect& rect) {
  return {rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1};
}

Point to_bpoint(gfx::Point point) { return {point.x, point.y}; }

// The modifiers of the message the window is handling.
ModifierFlags current_modifiers(const View& view) {
  const Message* message =
      view.window() != nullptr ? view.window()->current_message() : nullptr;
  return ModifierFlags::from_raw(static_cast<std::uint32_t>(
      message != nullptr ? message->get_int32("modifiers", 0) : 0));
}

// button_for() of a vertical bar: the arrow at \a where in \a bounds, the
// inset bounds, with buttons \a button_size high.
std::int32_t vertical_arrow_at(Point where, const Rect& bounds,
                               float button_size, bool double_arrows) {
  Rect rect(bounds.left, bounds.top, bounds.left + button_size,
            bounds.top + button_size);
  if (rect.contains(where)) {
    return arrow1;
  }

  if (double_arrows) {
    rect.offset_by(0.0, button_size);
    if (rect.contains(where)) {
      return arrow2;
    }

    rect.offset_to(bounds.left, bounds.bottom - (2 * button_size));
    if (rect.contains(where)) {
      return arrow3;
    }
  }
  rect.offset_to(bounds.left, bounds.bottom - button_size);
  if (rect.contains(where)) {
    return arrow4;
  }
  return noarrow;
}

// button_for() of a horizontal bar: the arrow at \a where in \a bounds, the
// inset bounds, with buttons \a button_size wide.
std::int32_t horizontal_arrow_at(Point where, const Rect& bounds,
                                 float button_size, bool double_arrows) {
  Rect rect(bounds.left, bounds.top, bounds.left + button_size,
            bounds.top + button_size);
  if (rect.contains(where)) {
    return arrow1;
  }

  if (double_arrows) {
    rect.offset_by(button_size, 0.0);
    if (rect.contains(where)) {
      return arrow2;
    }

    rect.offset_to(bounds.right - (2 * button_size), bounds.top);
    if (rect.contains(where)) {
      return arrow3;
    }
  }
  rect.offset_to(bounds.right - button_size, bounds.top);
  if (rect.contains(where)) {
    return arrow4;
  }
  return noarrow;
}

}  // namespace

ScrollBarInfo get_scroll_bar_info() {
  const std::lock_guard lock(scroll_bar_info_lock());
  return shared_scroll_bar_info();
}

std::expected<void, Error> set_scroll_bar_info(const ScrollBarInfo& info) {
  // The limits of Haiku's control_scrollbar().
  if (info.min_knob_size < minimum_knob_size ||
      info.min_knob_size > maximum_knob_size) {
    return std::unexpected(
        Error{.code = ErrorCode::invalid_argument,
              .message = "minKnobSize must be within 9 .. 50"});
  }
  const std::lock_guard lock(scroll_bar_info_lock());
  shared_scroll_bar_info() = info;
  return {};
}

// The scroll bar's private state: the scroll bar settings, the thumb's frame
// and the button that is pressed.
class ScrollBar::Private {
 public:
  explicit Private(widgets::ScrollBar* scroll_bar)
      : scroll_bar(scroll_bar),

        scroll_bar_info(get_scroll_bar_info()),
        thumb_frame(0.0, 0.0, -1.0, -1.0),

        click_offset(0.0, 0.0),

        button_down(noarrow) {
    scroll_bar_info.min_knob_size = static_cast<std::int32_t>(
        static_cast<float>(scroll_bar_info.min_knob_size) *
        (text::TextSystem::get_default().font_size(text::FontRole::plain) /
         12.0F));
  }

  widgets::ScrollBar* scroll_bar;
  bool enabled{true};

  ScrollBarInfo scroll_bar_info;

  // NewGUI: the repeater (Haiku: a thread)
  std::unique_ptr<MessageRunner> repeater;
  Clock::Time repeater_delay{};

  Rect thumb_frame;
  bool do_repeat{false};
  Point click_offset;
  float thumb_inc{0.0};
  float stop_value{0.0};

  bool up_arrows_enabled{true};
  bool down_arrows_enabled{true};

  bool border_highlighted{false};

  std::int8_t button_down;

  // NewGUI: an overlay scroll bar (18.15) is shown until then (never yet
  // without), and while the mouse is on it
  std::optional<Clock::Time> shown_until;
  bool mouse_inside = false;
};

ScrollBar::ScrollBar(gfx::Rect frame, std::string_view name, View* target,
                     float min, float max, layout::Orientation direction,
                     std::optional<ResizingMode> resizing_mode, ViewFlags flags)
    : View(frame, name, follow_left_top,
           flags | ViewFlag::will_draw | ViewFlag::full_update_on_resize |
               ViewFlag::frame_events),
      min_(min),
      max_(max),
      orientation_(direction) {
  set_view_color(std::nullopt);

  private_data_ = std::make_unique<Private>(this);

  set_target(target);

  // NewGUI: the range as set_range() keeps it, the value within it (Haiku
  // took both as given)
  std::tie(min_, max_) = normalized_range(min_, max_);
  value_ = std::clamp(value_, min_, max_);

  update_thumb_frame();
  update_arrow_buttons();

  set_resizing_mode(resizing_mode.value_or(
      direction == layout::Orientation::vertical
          ? ResizingMode{.horizontal = HorizontalFollow::right,
                         .vertical = VerticalFollow::top_bottom}
          : ResizingMode{.horizontal = HorizontalFollow::left_right,
                         .vertical = VerticalFollow::bottom}));
}

ScrollBar::ScrollBar(std::string_view name, View* target, float min, float max,
                     layout::Orientation direction, ViewFlags flags)
    : View(name, flags | ViewFlag::will_draw | ViewFlag::full_update_on_resize |
                     ViewFlag::frame_events),
      min_(min),
      max_(max),
      orientation_(direction) {
  set_view_color(std::nullopt);

  private_data_ = std::make_unique<Private>(this);

  set_target(target);

  // NewGUI: the range as set_range() keeps it, the value within it (Haiku
  // took both as given)
  std::tie(min_, max_) = normalized_range(min_, max_);
  value_ = std::clamp(value_, min_, max_);

  update_thumb_frame();
  update_arrow_buttons();
}

ScrollBar::~ScrollBar() { set_target(static_cast<View*>(nullptr)); }

void ScrollBar::attached_to_window() {
  View::attached_to_window();
  // NewGUI: arrows and overlay are the window's look's (18.13, 18.15)
  update_thumb_frame();
}

void ScrollBar::draw(look::DrawContext& context) {
  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  const gfx::Color text = context.palette.get(look::ColorRole::panel_text);
  const look::ControlLook& look = this->look();

  look::ControlStateFlags flags;
  const bool scrolling_enabled =
      min_ < max_ && proportion_ >= 0.0F && proportion_ < 1.0F;
  if (scrolling_enabled) {
    flags |= look::ControlState::partially_activated;
  }

  if (!private_data_->enabled || !scrolling_enabled) {
    flags |= look::ControlState::disabled;
  }

  const bool is_focused = private_data_->border_highlighted;
  if (is_focused) {
    flags |= look::ControlState::focused;
  }

  // NewGUI: over the content only the thumb, while shown (18.15)
  if (is_overlay()) {
    draw_overlay(context, flags, scrolling_enabled);
    return;
  }

  const bool double_arrows = this->double_arrows();
  const bool arrows = this->arrows();

  const auto button_flags = [&](std::int32_t button) {
    return private_data_->button_down == button
               ? flags | look::ControlState::activated
               : flags;
  };

  // draw border
  Rect rect = to_brect(bounds());
  look.draw_scroll_bar_border(context, from_rect(rect), base, flags,
                              orientation_);

  // inset past border
  rect.inset_by(1, 1);

  // draw arrows buttons; NewGUI: a look may have none (18.13)
  Rect thumb_bg = rect;
  if (!arrows) {
    // the thumb moves along the whole bar
  } else if (orientation_ == layout::Orientation::horizontal) {
    Rect button_frame(rect.left, rect.top, rect.left + rect.height(),
                      rect.bottom);

    look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                button_flags(arrow1),
                                look::ArrowDirection::left, orientation_,
                                private_data_->button_down == arrow1);

    if (double_arrows) {
      button_frame.offset_by(rect.height() + 1, 0.0F);
      look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                  button_flags(arrow2),
                                  look::ArrowDirection::right, orientation_,
                                  private_data_->button_down == arrow2);

      button_frame.offset_to(rect.right - ((rect.height() * 2) + 1), rect.top);
      look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                  button_flags(arrow3),
                                  look::ArrowDirection::left, orientation_,
                                  private_data_->button_down == arrow3);

      thumb_bg.left += rect.height() * 2 + 2;
      thumb_bg.right -= rect.height() * 2 + 2;
    } else {
      thumb_bg.left += rect.height() + 1;
      thumb_bg.right -= rect.height() + 1;
    }

    button_frame.offset_to(rect.right - rect.height(), rect.top);
    look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                button_flags(arrow4),
                                look::ArrowDirection::right, orientation_,
                                private_data_->button_down == arrow4);
  } else {
    Rect button_frame(rect.left, rect.top, rect.right, rect.top + rect.width());

    look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                button_flags(arrow1), look::ArrowDirection::up,
                                orientation_,
                                private_data_->button_down == arrow1);

    if (double_arrows) {
      button_frame.offset_by(0, rect.width() + 1);
      look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                  button_flags(arrow2),
                                  look::ArrowDirection::down, orientation_,
                                  private_data_->button_down == arrow2);

      button_frame.offset_to(rect.left, rect.bottom - ((rect.width() * 2) + 1));
      look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                  button_flags(arrow3),
                                  look::ArrowDirection::up, orientation_,
                                  private_data_->button_down == arrow3);

      thumb_bg.top += rect.width() * 2 + 2;
      thumb_bg.bottom -= rect.width() * 2 + 2;
    } else {
      thumb_bg.top += rect.width() + 1;
      thumb_bg.bottom -= rect.width() + 1;
    }

    button_frame.offset_to(rect.left, rect.bottom - rect.width());
    look.draw_scroll_bar_button(context, from_rect(button_frame), base, text,
                                button_flags(arrow4),
                                look::ArrowDirection::down, orientation_,
                                private_data_->button_down == arrow4);
  }

  // fill background besides the thumb
  rect = private_data_->thumb_frame;
  if (orientation_ == layout::Orientation::horizontal) {
    gfx::Rect left_of_thumb = from_rect(
        Rect(thumb_bg.left, thumb_bg.top, rect.left - 1, thumb_bg.bottom));
    gfx::Rect right_of_thumb = from_rect(
        Rect(rect.right + 1, thumb_bg.top, thumb_bg.right, thumb_bg.bottom));
    look.draw_scroll_bar_background(context, left_of_thumb, right_of_thumb,
                                    base, flags, orientation_);
  } else {
    gfx::Rect top_of_thumb = from_rect(
        Rect(thumb_bg.left, thumb_bg.top, thumb_bg.right, rect.top - 1));
    gfx::Rect bottom_of_thumb = from_rect(
        Rect(thumb_bg.left, rect.bottom + 1, thumb_bg.right, thumb_bg.bottom));
    look.draw_scroll_bar_background(context, top_of_thumb, bottom_of_thumb,
                                    base, flags, orientation_);
  }

  // draw thumb
  gfx::Rect thumb = from_rect(private_data_->thumb_frame);
  look.draw_scroll_bar_thumb(
      context, thumb, context.palette.get(look::ColorRole::scroll_bar_thumb),
      flags, orientation_, private_data_->scroll_bar_info.knob);
}

void ScrollBar::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);
  update_thumb_frame();
}

void ScrollBar::message_received(Message* message) {
  switch (message->what) {
    case msg_repeat:
      repeat();
      break;

    case msg_look_changed:
      // NewGUI: the new look may have arrows or lie over the content
      update_thumb_frame();
      invalidate();
      View::message_received(message);
      break;

    case msg_mouse_wheel_changed: {
      // Must handle this here since BView checks for the existence of
      // scrollbars, which a scrollbar itself does not have
      const float delta_x = message->get_float("be:wheel_delta_x", 0.0F);
      float delta_y = message->get_float("be:wheel_delta_y", 0.0F);

      if (delta_x == 0.0F && delta_y == 0.0F) {
        break;
      }

      if (delta_x != 0.0F && delta_y == 0.0F) {
        delta_y = delta_x;
      }

      (void)scroll_with_mouse_wheel_delta(this, delta_y);
      // NewGUI: done; Haiku fell through to BView, which passed the
      // wheel on to the parents as well.
      break;
    }

    default:
      View::message_received(message);
  }
}

// draw() of an overlay scroll bar: the thumb only, while shown (18.15).
void ScrollBar::draw_overlay(look::DrawContext& context,
                             look::ControlStateFlags flags,
                             bool scrolling_enabled) {
  const look::ControlLook& look = this->look();
  const float opacity = overlay_opacity();
  if (opacity > 0 && opacity < 1 && window() != nullptr) {
    delayed_invalidate(overlay_fade_step);
  }
  if (opacity <= 0 || !scrolling_enabled) {
    return;
  }
  if (private_data_->mouse_inside) {
    flags |= look::ControlState::hover;
  }
  look.draw_overlay_scroll_bar(
      context, bounds(), from_rect(private_data_->thumb_frame),
      context.palette.get(look::ColorRole::scroll_bar_thumb), flags,
      orientation_, opacity);
}

void ScrollBar::mouse_down(gfx::Point point) {
  if (!private_data_->enabled || min_ == max_) {
    return;
  }

  set_mouse_event_mask(EventMask::pointer);

  const Message* current =
      window() != nullptr ? window()->current_message() : nullptr;
  const std::int32_t buttons =
      current != nullptr ? current->get_int32("buttons", 1) : 1;

  const Point where = to_bpoint(point);
  if ((buttons & secondary_mouse_button) != 0) {
    // special absolute scrolling: move thumb to where we clicked
    scroll_to_click(point);
    return;
  }

  // hit test for the thumb
  if (private_data_->thumb_frame.contains(where)) {
    private_data_->button_down = thumb_button;
    private_data_->click_offset = private_data_->thumb_frame.left_top() - where;
    invalidate();
    return;
  }

  // hit test for arrows or empty area
  float scroll_value = 0.0;

  // pressing the shift key scrolls faster
  const float button_step_size =
      current_modifiers(*this).has(Modifier::shift) ? large_step_ : small_step_;

  private_data_->button_down = static_cast<std::int8_t>(button_for(point));
  switch (private_data_->button_down) {
    case arrow1:
      scroll_value = -button_step_size;
      break;

    case arrow2:
      scroll_value = button_step_size;
      break;

    case arrow3:
      scroll_value = -button_step_size;
      break;

    case arrow4:
      scroll_value = button_step_size;
      break;

    case noarrow:
      // we hit the empty area, figure out which side of the thumb
      scroll_value = empty_area_step(point);
      update_target_value(point);
      break;

    default:
      break;
  }

  if (scroll_value != 0.0F) {
    set_value(value_ + scroll_value);
    invalidate();

    // launch the repeat thread
    // NewGUI: a message runner on the window's looper
    private_data_->repeater_delay = Clock::get_default().now() + repeat_delay;
    private_data_->thumb_inc = scroll_value;
    private_data_->do_repeat = true;
    if (private_data_->repeater == nullptr && window() != nullptr) {
      private_data_->repeater = std::make_unique<MessageRunner>(
          Messenger(this), Message(msg_repeat), repeat_interval);
    }
  }
}

// A secondary click: moves the middle of the thumb to \a point.
void ScrollBar::scroll_to_click(gfx::Point point) {
  const Point where = to_bpoint(point);
  private_data_->button_down = thumb_button;
  private_data_->click_offset = private_data_->thumb_frame.left_top() - where;
  if (orientation() == layout::Orientation::horizontal) {
    private_data_->click_offset.x = -private_data_->thumb_frame.width() / 2;
  } else {
    private_data_->click_offset.y = -private_data_->thumb_frame.height() / 2;
  }

  const Point target = where + private_data_->click_offset;
  set_value(value_for({target.x, target.y}));
}

// A click at \a point on the empty area: a large step toward that side of
// the thumb.
float ScrollBar::empty_area_step(gfx::Point point) const {
  const Point where = to_bpoint(point);
  if (orientation_ == layout::Orientation::vertical) {
    if (where.y < private_data_->thumb_frame.top) {
      return -large_step_;
    }
    return large_step_;
  }
  if (where.x < private_data_->thumb_frame.left) {
    return -large_step_;
  }
  return large_step_;
}

void ScrollBar::mouse_moved(gfx::Point point, MouseTransit transit,
                            const Message* /* dragged*/) {
  // NewGUI: an overlay scroll bar shows itself while the mouse is on it
  // and for a moment after (18.15)
  if (is_overlay()) {
    const bool inside = transit != MouseTransit::exited &&
                        transit != MouseTransit::outside &&
                        bounds().contains(point);
    if (inside != private_data_->mouse_inside) {
      private_data_->mouse_inside = inside;
      show_overlay();
    }
  }

  if (!private_data_->enabled || min_ >= max_ || proportion_ >= 1.0F ||
      proportion_ < 0.0F) {
    return;
  }

  if (private_data_->button_down != noarrow) {
    if (private_data_->button_down == thumb_button) {
      const Point target = to_bpoint(point) + private_data_->click_offset;
      set_value(value_for({target.x, target.y}));
    } else {
      // suspend the repeating if the mouse is not over the button
      const bool repeat =
          button_rect_for(private_data_->button_down).contains(point);
      if (private_data_->do_repeat != repeat) {
        private_data_->do_repeat = repeat;
        invalidate();
      }
    }
  } else {
    // update the value at which we want to stop repeating
    if (private_data_->do_repeat) {
      update_target_value(point);
      // we might have to turn around
      if ((value_ < private_data_->stop_value &&
           private_data_->thumb_inc < 0) ||
          (value_ > private_data_->stop_value &&
           private_data_->thumb_inc > 0)) {
        private_data_->thumb_inc = -private_data_->thumb_inc;
      }
    }
  }
}

void ScrollBar::mouse_up(gfx::Point /* where*/) {
  invalidate();
  end_tracking();
}

void ScrollBar::detached_from_window() {
  // the window drops the mouse capture of a view that leaves, so no release
  // will come for a press
  end_tracking();
  View::detached_from_window();
}

// The press is over: nothing is dragged or repeated any more.
void ScrollBar::end_tracking() {
  private_data_->button_down = noarrow;
  // NewGUI: the repeater stops at once
  private_data_->repeater.reset();
  private_data_->do_repeat = false;
}

void ScrollBar::window_activated(bool active) {
  private_data_->enabled = active;
  // NewGUI: a bar works only in an active window, so a press ends with the
  // activation; whether the release still arrives is up to the platform
  if (!active) {
    end_tracking();
  }
  invalidate();
}

void ScrollBar::set_value(float value) {
  if (value > max_) {
    value = max_;
  } else if (value < min_) {
    value = min_;
  } else if (std::isnan(value) || std::isinf(value)) {
    return;
  }

  value = std::round(value);

  if (value == value_) {
    return;
  }

  value_ = value;

  update_thumb_frame();
  update_arrow_buttons();
  // NewGUI: an overlay scroll bar shows itself while it scrolls (18.15)
  if (is_overlay()) {
    show_overlay();
  }

  value_changed(value_);
}

float ScrollBar::value() const { return value_; }

void ScrollBar::value_changed(float new_value) {
  if (target_ != nullptr) {
    // cache target bounds
    const gfx::Rect target_bounds = target_->bounds();
    // if vertical, check bounds top and scroll if different from new_value
    if (orientation_ == layout::Orientation::vertical &&
        target_bounds.y0 != new_value) {
      target_->scroll_by(0.0, new_value - target_bounds.y0);
    }

    // if horizontal, check bounds left and scroll if different from new_value
    if (orientation_ == layout::Orientation::horizontal &&
        target_bounds.x0 != new_value) {
      target_->scroll_by(new_value - target_bounds.x0, 0.0);
    }
  }

  set_value(new_value);
}

void ScrollBar::set_proportion(float value) {
  // NewGUI: NaN keeps the old proportion (ADR-138); it passes every
  // comparison below
  if (std::isnan(value)) {
    return;
  }
  if (value < 0.0F) {
    value = 0.0F;
  } else if (value > 1.0F) {
    value = 1.0F;
  }

  if (value == proportion_) {
    return;
  }

  const bool old_enabled = private_data_->enabled && min_ < max_ &&
                           proportion_ < 1.0F && proportion_ >= 0.0F;

  proportion_ = value;

  const bool new_enabled = private_data_->enabled && min_ < max_ &&
                           proportion_ < 1.0F && proportion_ >= 0.0F;

  update_thumb_frame();

  if (old_enabled != new_enabled) {
    invalidate();
  }
}

float ScrollBar::proportion() const { return proportion_; }

void ScrollBar::set_range(float min, float max) {
  std::tie(min, max) = normalized_range(min, max);

  if (min_ == min && max_ == max) {
    return;
  }

  min_ = min;
  max_ = max;

  if (value_ < min_ || value_ > max_) {
    set_value(value_);
  } else {
    update_thumb_frame();
  }
}

Range<float> ScrollBar::range() const { return {.min = min_, .max = max_}; }

void ScrollBar::set_steps(float small_step, float large_step) {
  // Steps are whole numbers, as in Haiku (the BeBook asks for integer values
  // in the float parameters); they may be set before the scroll bar is in a
  // window.
  // NewGUI: a step that is no finite number keeps its old value (ADR-138)
  small_step = std::isfinite(small_step) ? std::round(small_step) : small_step_;
  large_step = std::isfinite(large_step) ? std::round(large_step) : large_step_;
  if (small_step_ == small_step && large_step_ == large_step) {
    return;
  }

  small_step_ = small_step;
  large_step_ = large_step;

  if (proportion_ == 0.0F) {
    // special case, proportion is based on large_step_ if it was never
    // set, so it means we need to invalidate here
    update_thumb_frame();
    invalidate();
  }
}

void ScrollBar::get_steps(float* small_step, float* large_step) const {
  if (small_step != nullptr) {
    *small_step = small_step_;
  }

  if (large_step != nullptr) {
    *large_step = large_step_;
  }
}

// The place where \a view names its scroll bar of this bar's orientation.
ScrollBar*& ScrollBar::registration_in(View& view) const {
  return orientation_ == layout::Orientation::vertical ? view.ver_scroller_
                                                       : view.hor_scroller_;
}

void ScrollBar::set_target(View* target) {
  // A view names one bar per orientation, and a bar has a target exactly
  // while that view names it: View's destructor and this one's rely on it.
  if (target_ != nullptr) {
    // unset the previous target's scrollbar pointer
    ScrollBar*& registered = registration_in(*target_);
    if (registered == this) {
      registered = nullptr;
    }
  }

  target_ = target;
  if (target_ != nullptr) {
    // the bar that scrolled the target so far lets go of it
    ScrollBar* const previous = registration_in(*target_);
    if (previous != nullptr && previous != this) {
      previous->set_target(static_cast<View*>(nullptr));
    }
    registration_in(*target_) = this;
  }
}

void ScrollBar::set_target(std::string_view target_name) {
  // As in BeOS and Haiku, the target stays as it is if no view of the name
  // is found.
  // NewGUI: without a window nothing happens (Haiku: debugger()).
  if (window() == nullptr) {
    return;
  }

  View* target = window()->find_view(target_name);
  if (target != nullptr) {
    set_target(target);
  }
}

View* ScrollBar::target() const { return target_; }

void ScrollBar::set_orientation(layout::Orientation direction) {
  if (orientation_ == direction) {
    return;
  }

  // the target names its bars by orientation: left under the old one,
  // entered under the new one
  View* const target = target_;
  set_target(static_cast<View*>(nullptr));
  orientation_ = direction;
  set_target(target);
  invalidate_layout();
  invalidate();
}

layout::Orientation ScrollBar::orientation() const { return orientation_; }

void ScrollBar::set_border_highlighted(bool highlight) {
  if (private_data_->border_highlighted == highlight) {
    return;
  }

  private_data_->border_highlighted = highlight;
  invalidate();
}

void ScrollBar::get_preferred_size(float* width, float* height) {
  // NewGUI: pixel counts; the look's scroll_bar_width() is Haiku's size
  // (GetScrollBarWidth(), the extent of an inclusive rectangle), one less
  // than the pixels the bar takes.
  const look::ControlLook& look = this->look();
  const text::TextSystem& text = text::TextSystem::get_default();
  if (orientation_ == layout::Orientation::vertical) {
    if (width != nullptr) {
      *width = look.scroll_bar_width(text, layout::Orientation::vertical) + 1;
    }
    if (height != nullptr) {
      *height = minimum_size().h;
    }
  } else if (orientation_ == layout::Orientation::horizontal) {
    if (width != nullptr) {
      *width = minimum_size().w;
    }
    if (height != nullptr) {
      *height =
          look.scroll_bar_width(text, layout::Orientation::horizontal) + 1;
    }
  }
}

gfx::Size ScrollBar::min_size() {
  return layout::LayoutUtils::compose_size(explicit_min_size(), minimum_size());
}

gfx::Size ScrollBar::max_size() {
  gfx::Size max_size{};
  get_preferred_size(&max_size.w, &max_size.h);
  if (orientation_ == layout::Orientation::horizontal) {
    max_size.w = layout::size_unlimited;
  } else {
    max_size.h = layout::size_unlimited;
  }
  return layout::LayoutUtils::compose_size(explicit_max_size(), max_size);
}

gfx::Size ScrollBar::preferred_size() {
  gfx::Size preferred_size{};
  get_preferred_size(&preferred_size.w, &preferred_size.h);
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           preferred_size);
}

// NewGUI: whether the look gives scroll bars arrow buttons (18.13); over
// the content they have none (18.15).
bool ScrollBar::arrows() const {
  return !is_overlay() && look().has_scroll_bar_arrows();
}

bool ScrollBar::is_overlay() const {
  switch (private_data_->scroll_bar_info.style) {
    case ScrollBarStyle::legacy:
      return false;
    case ScrollBarStyle::overlay:
      return true;
    case ScrollBarStyle::from_look:
      break;
  }
  return look().scroll_bars_overlay();
}

// NewGUI: shows an overlay scroll bar for overlay_shown from now (18.15).
void ScrollBar::show_overlay() {
  private_data_->shown_until = Clock::get_default().now() + overlay_shown;
  invalidate();
  if (window() != nullptr) {
    delayed_invalidate(overlay_shown);
  }
}

// NewGUI: how much an overlay scroll bar shows: fully while the mouse is on
// it or a part of it is pressed, and until shown_until, then less over
// overlay_fade (18.15).
float ScrollBar::overlay_opacity() const {
  if (private_data_->mouse_inside || private_data_->button_down != noarrow) {
    return 1;
  }
  if (!private_data_->shown_until.has_value()) {
    return 0;
  }
  const Clock::Time now = Clock::get_default().now();
  if (now < *private_data_->shown_until) {
    return 1;
  }
  const auto faded = now - *private_data_->shown_until;
  if (faded >= overlay_fade) {
    return 0;
  }
  return 1 - (static_cast<float>(faded.count()) /
              static_cast<float>(overlay_fade.count()));
}

bool ScrollBar::double_arrows() const {
  if (!private_data_->scroll_bar_info.double_arrows || !arrows()) {
    return false;
  }

  // if there is not enough room, switch to single arrows even though
  // double arrows is specified
  const Rect bounds = to_brect(this->bounds());
  const auto min_knob_size =
      static_cast<float>(private_data_->scroll_bar_info.min_knob_size);
  if (orientation_ == layout::Orientation::horizontal) {
    return bounds.width() > (bounds.height() + 1) * 4 + min_knob_size * 2;
  }
  return bounds.height() > (bounds.width() + 1) * 4 + min_knob_size * 2;
}

void ScrollBar::update_thumb_frame() {
  Rect bounds = to_brect(this->bounds());
  bounds.inset_by(1.0, 1.0);

  const Rect old_frame = private_data_->thumb_frame;
  private_data_->thumb_frame = bounds;
  auto min_size =
      static_cast<float>(private_data_->scroll_bar_info.min_knob_size);
  float max_size = 0.0F;
  float button_size = 0.0F;

  // assume square buttons
  if (orientation_ == layout::Orientation::vertical) {
    max_size = bounds.height();
    button_size = bounds.width() + 1.0F;
  } else {
    max_size = bounds.width();
    button_size = bounds.height() + 1.0F;
  }

  const bool arrows = this->arrows();
  if (!arrows) {
    // NewGUI: no buttons (18.13)
  } else if (double_arrows()) {
    // subtract the size of four buttons
    max_size -= button_size * 4;
  } else {
    // subtract the size of two buttons
    max_size -= button_size * 2;
  }
  // visual adjustments (room for darker line between thumb and buttons)
  if (arrows) {
    max_size--;
  }

  float thumb_size = 0.0F;
  if (private_data_->scroll_bar_info.proportional) {
    float proportion = proportion_;
    if (min_ >= max_ || proportion > 1.0F || proportion < 0.0F) {
      proportion = 1.0F;
    }

    if (proportion == 0.0F) {
      // Special case a proportion of 0.0, use the large step value
      // in that case (min_ >= max_ is handled above)
      // This calculation is based on the assumption that "large step"
      // scrolls by one "page size".
      proportion = large_step_ / (2 * (max_ - min_));
      proportion = std::min(proportion, 1.0F);
    }
    thumb_size = max_size * proportion;
    thumb_size = std::max(thumb_size, min_size);
  } else {
    thumb_size = min_size;
  }

  thumb_size = std::floor(thumb_size + 0.5F);
  thumb_size--;

  // the thumb can be scrolled within the remaining area "max_size - thumb_size
  // - 1.0" (NewGUI: without arrows up to the bar's end, 18.13)
  float offset = 0.0F;
  if (max_ > min_) {
    offset = std::floor(((value_ - min_) / (max_ - min_)) *
                        (max_size - thumb_size - (arrows ? 1.0F : 0.0F)));
  }

  if (!arrows) {
    // NewGUI: from the start of the bar (18.13)
  } else if (double_arrows()) {
    offset += button_size * 2;
  } else {
    offset += button_size;
  }

  // visual adjustments (room for darker line between thumb and buttons)
  if (arrows) {
    offset++;
  }

  if (orientation_ == layout::Orientation::vertical) {
    private_data_->thumb_frame.bottom =
        private_data_->thumb_frame.top + thumb_size;
    private_data_->thumb_frame.offset_by(0.0, offset);
  } else {
    private_data_->thumb_frame.right =
        private_data_->thumb_frame.left + thumb_size;
    private_data_->thumb_frame.offset_by(offset, 0.0);
  }

  // NewGUI: the whole view is recorded anew (11.4).
  if (private_data_->thumb_frame != old_frame) {
    invalidate();
  }
}

float ScrollBar::value_for(gfx::Point where) const {
  Rect bounds = to_brect(this->bounds());
  bounds.inset_by(1.0F, 1.0F);

  float offset = 0.0F;
  float thumb_size = 0.0F;
  float max_size = 0.0F;
  float button_size = 0.0F;

  if (orientation_ == layout::Orientation::vertical) {
    offset = where.y;
    thumb_size = private_data_->thumb_frame.height();
    max_size = bounds.height();
    button_size = bounds.width() + 1.0F;
  } else {
    offset = where.x;
    thumb_size = private_data_->thumb_frame.width();
    max_size = bounds.width();
    button_size = bounds.height() + 1.0F;
  }

  const bool arrows = this->arrows();
  if (!arrows) {
    // NewGUI: no buttons (18.13); the thumb moves from the bar's start
    // after its border
    offset -= orientation_ == layout::Orientation::vertical ? bounds.top
                                                            : bounds.left;
  } else if (double_arrows()) {
    // subtract the size of four buttons
    max_size -= button_size * 4;
    // convert point to inside of area between buttons
    offset -= button_size * 2;
  } else {
    // subtract the size of two buttons
    max_size -= button_size * 2;
    // convert point to inside of area between buttons
    offset -= button_size;
  }
  // visual adjustments (room for darker line between thumb and buttons)
  if (arrows) {
    max_size--;
    offset++;
  }

  return std::round(min_ +
                    (offset / (max_size - thumb_size) * (max_ - min_ + 1.0F)));
}

std::int32_t ScrollBar::button_for(gfx::Point point) const {
  // NewGUI: a look without arrows (18.13)
  if (!arrows()) {
    return noarrow;
  }

  const Point where = to_bpoint(point);
  Rect bounds = to_brect(this->bounds());
  bounds.inset_by(1.0F, 1.0F);

  const float button_size = orientation_ == layout::Orientation::vertical
                                ? bounds.width() + 1.0F
                                : bounds.height() + 1.0F;

  if (orientation_ == layout::Orientation::vertical) {
    return vertical_arrow_at(where, bounds, button_size, double_arrows());
  }
  return horizontal_arrow_at(where, bounds, button_size, double_arrows());
}

gfx::Rect ScrollBar::button_rect_for(std::int32_t button) const {
  Rect bounds = to_brect(this->bounds());
  bounds.inset_by(1.0F, 1.0F);

  const float button_size = orientation_ == layout::Orientation::vertical
                                ? bounds.width() + 1.0F
                                : bounds.height() + 1.0F;

  Rect rect(bounds.left, bounds.top, bounds.left + button_size - 1.0F,
            bounds.top + button_size - 1.0F);

  if (orientation_ == layout::Orientation::vertical) {
    switch (button) {
      case arrow1:
        break;

      case arrow2:
        rect.offset_by(0.0, button_size);
        break;

      case arrow3:
        rect.offset_to(bounds.left, bounds.bottom - (2 * button_size) + 1);
        break;

      case arrow4:
        rect.offset_to(bounds.left, bounds.bottom - button_size + 1);
        break;

      default:
        break;
    }
  } else {
    switch (button) {
      case arrow1:
        break;

      case arrow2:
        rect.offset_by(button_size, 0.0);
        break;

      case arrow3:
        rect.offset_to(bounds.right - (2 * button_size) + 1, bounds.top);
        break;

      case arrow4:
        rect.offset_to(bounds.right - button_size + 1, bounds.top);
        break;

      default:
        break;
    }
  }

  return from_rect(rect);
}

void ScrollBar::update_target_value(gfx::Point where) {
  if (orientation_ == layout::Orientation::vertical) {
    private_data_->stop_value = value_for(
        {where.x, where.y - (private_data_->thumb_frame.height() / 2.0F)});
  } else {
    private_data_->stop_value = value_for(
        {where.x - (private_data_->thumb_frame.width() / 2.0F), where.y});
  }
}

void ScrollBar::update_arrow_buttons() {
  const bool up_enabled = value_ > min_;
  if (private_data_->up_arrows_enabled != up_enabled) {
    private_data_->up_arrows_enabled = up_enabled;
    invalidate();
  }

  const bool down_enabled = value_ < max_;
  if (private_data_->down_arrows_enabled != down_enabled) {
    private_data_->down_arrows_enabled = down_enabled;
    invalidate();
  }
}

void ScrollBar::repeat() {
  // One round of Haiku's ButtonRepeaterThread(): wait for the delay after
  // the press, then step while the button is held over it.
  if (private_data_->repeater == nullptr ||
      Clock::get_default().now() < private_data_->repeater_delay) {
    return;
  }

  if (private_data_->do_repeat) {
    const float value = this->value() + private_data_->thumb_inc;
    if (private_data_->button_down == noarrow) {
      // in this case we want to stop when we're under the mouse
      if (private_data_->thumb_inc > 0.0F &&
          value <= private_data_->stop_value) {
        set_value(value);
      }
      if (private_data_->thumb_inc < 0.0F &&
          value >= private_data_->stop_value) {
        set_value(value);
      }
    } else {
      set_value(value);
    }
  }
}

gfx::Size ScrollBar::minimum_size() const {
  // NewGUI: pixel counts
  gfx::Size min_size{};
  const auto min_knob_size =
      static_cast<float>(private_data_->scroll_bar_info.min_knob_size);
  // NewGUI: without arrows (18.13) the thumb's room alone
  const float arrows = this->arrows() ? 1.0F : 0.0F;
  if (orientation_ == layout::Orientation::horizontal) {
    min_size.w = arrows * 2 * v_scroll_bar_width + 2 * min_knob_size + 1;
    min_size.h = h_scroll_bar_height + 1;
  } else {
    min_size.w = v_scroll_bar_width + 1;
    min_size.h = arrows * 2 * h_scroll_bar_height + 2 * min_knob_size + 1;
  }

  return min_size;
}

void ScrollBar::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::scroll_bar;
  const Range<float> limits = range();
  float small = 0;
  float large = 0;
  get_steps(&small, &large);
  info->numeric_value = value();
  info->minimum = limits.min;
  info->maximum = limits.max;
  info->step = small;
  info->actions |= accessibility::AccessibleAction::increment |
                   accessibility::AccessibleAction::decrement;
}

std::expected<void, Error> ScrollBar::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (action != accessibility::AccessibleAction::increment &&
      action != accessibility::AccessibleAction::decrement) {
    return View::perform_accessible_action(action, data);
  }
  float small = 0;
  float large = 0;
  get_steps(&small, &large);
  set_value(value() + (action == accessibility::AccessibleAction::increment
                           ? small
                           : -small));
  return {};
}

}  // namespace ngui::widgets
