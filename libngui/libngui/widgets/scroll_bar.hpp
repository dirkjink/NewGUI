/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/support_defs.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

/*! Where scroll bars lie (NewGUI, specification 18.15). */
enum class ScrollBarStyle : std::uint8_t {
  from_look, /*!< As the look has them (ControlLook::scroll_bars_overlay()). */
  legacy,    /*!< Beside the content, always shown (Haiku's). */
  overlay    /*!< Over the content, shown while it scrolls or the mouse is on
                  them. */
};

/*! How scroll bars look and behave, for all of them (Haiku's
    scroll_bar_info). Haiku's defaults. */
struct NGUI_EXPORT ScrollBarInfo {
  bool proportional = true;
  /*!< The thumb shows the visible part. */
  bool double_arrows = false;
  /*!< Two arrows at each end. */
  look::KnobStyle knob = look::KnobStyle::none;
  /*!< The grip on the thumb. */
  std::int32_t min_knob_size = 15;
  /*!< The smallest thumb at a 12 pixel font, 9 .. 50. */
  ScrollBarStyle style = ScrollBarStyle::from_look;
  /*!< NewGUI: over the content or beside it (18.15). */

  bool operator==(const ScrollBarInfo& other) const = default;
  /*!< All fields equal. */
};

/*! The settings of scroll bars made from now on (Haiku's
    get_scroll_bar_info()). Thread-safe. */
NGUI_EXPORT
ScrollBarInfo get_scroll_bar_info();

/*! Changes the settings of scroll bars made from now on (Haiku's
    set_scroll_bar_info()); invalid_argument if min_knob_size is not within
    9 .. 50. Thread-safe. */
NGUI_EXPORT
std::expected<void, Error> set_scroll_bar_info(const ScrollBarInfo& info);

/*! A scroll bar (Haiku's BScrollBar): a value from a minimum to a maximum,
    shown by a thumb between arrow buttons, that scrolls its target view.
    Dragging the thumb, clicking the arrows (with Shift a large step) or
    the empty area (a large step), holding them down (repeated after
    300 ms, every 25 ms) and the mouse wheel change it; the secondary
    button moves the thumb where it is clicked.

    Differences to Haiku: buttons repeat with a MessageRunner on the
    window's clock (Clock::get_default()) instead of a thread of its own, so a
    repeat needs the bar in a window; the mouse wheel over the bar is not
    passed on to its parents as well. Sizes are pixel counts, one more than
    Haiku's.
*/
class NGUI_EXPORT ScrollBar : public View {
 public:
  ScrollBar(gfx::Rect frame, std::string_view name, View* target, float min,
            float max, layout::Orientation direction);
  /*!< A scroll bar at \a frame for \a target (may be
       nullptr), following its parent's right or bottom
       side. */
  ScrollBar(std::string_view name, View* target, float min, float max,
            layout::Orientation direction);
  /*!< A scroll bar for a layout. */
  ~ScrollBar() override;
  /*!< Stops scrolling its target. */

  void attached_to_window() override;
  /*!< NewGUI: places the thumb for the window's look,
       which may have no arrows or lie over the content. */
  void draw(look::DrawContext& context) override;
  /*!< Border, arrows, background and thumb. */
  void frame_resized(float width, float height) override;
  /*!< Moves the thumb to the new size. */
  void message_received(Message* message) override;
  /*!< The mouse wheel and the repeat of a held button. */
  void mouse_down(gfx::Point where) override;
  /*!< Starts dragging the thumb or scrolling by a step. */
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Drags the thumb, or pauses a repeat outside its
       button. */
  void mouse_up(gfx::Point where) override;
  /*!< Ends dragging or repeating. */
  void window_activated(bool active) override;
  /*!< Works only in an active window, as in Haiku. */

  void set_value(float value);
  /*!< Sets the value, rounded and kept within the range,
       and calls value_changed(). */
  float value() const;
  /*!< The value. */
  virtual void value_changed(float new_value);
  /*!< Hook: scrolls the target to \a new_value. */

  void set_proportion(float value);
  /*!< The visible part of the target, 0 to 1; the size of
       a proportional thumb. */
  float proportion() const;
  /*!< The visible part of the target. */

  void set_range(float min, float max);
  /*!< The range of the value, rounded; invalid ranges
       become 0 .. 0. */
  void get_range(float* min, float* max) const;
  /*!< The range; each pointer may be nullptr. */

  void set_steps(float small_step, float large_step);
  /*!< The steps of an arrow and of a page, rounded. */
  void get_steps(float* small_step, float* large_step) const;
  /*!< The steps; each pointer may be nullptr. */

  void set_target(View* target);
  /*!< The view it scrolls, or nullptr. */
  void set_target(std::string_view target_name);
  /*!< The view of its window named \a target_name; nothing
       happens without a window or such a view. */
  View* target() const;
  /*!< The view it scrolls. */

  void set_orientation(layout::Orientation direction);
  /*!< Horizontal or vertical. */
  layout::Orientation orientation() const;
  /*!< Horizontal or vertical. */

  void set_border_highlighted(bool highlight);
  /*!< Draws the border as focused (for a ScrollView). */
  bool is_overlay() const;
  /*!< NewGUI: whether it lies over its content, shown
       only while it scrolls or the mouse is on it
       (18.15): the style of its ScrollBarInfo, or the
       look's. */

  void get_preferred_size(float* width, float* height) override;
  /*!< The look's scroll bar width across, the minimum
       along. */
  gfx::Size min_size() override;
  /*!< Room for two arrows and two minimal thumbs. */
  gfx::Size max_size() override;
  /*!< Unlimited along the bar. */
  gfx::Size preferred_size() override;
  /*!< get_preferred_size(). */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role scroll_bar: the value in its range, the small step;
       increment and decrement. */
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;
  /*!< Increment and Decrement by the small step. */

 private:
  class Private;
  friend class Private;

  bool arrows() const;
  void show_overlay();
  float overlay_opacity() const;
  bool double_arrows() const;
  void update_thumb_frame();
  float value_for(gfx::Point where) const;
  std::int32_t button_for(gfx::Point where) const;
  gfx::Rect button_rect_for(std::int32_t button) const;
  void update_target_value(gfx::Point where);
  void update_arrow_buttons();
  void repeat();
  gfx::Size minimum_size() const;

  float min_;
  float max_;
  float small_step_ = 1.0f;
  float large_step_ = 10.0f;
  float value_ = 0.0f;
  float proportion_ = 0.0f;
  View* target_ = nullptr;
  layout::Orientation orientation_;

  std::unique_ptr<Private> private_data_;
};

}  // namespace ngui::widgets
