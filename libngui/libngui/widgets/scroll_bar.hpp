/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ScrollBar: scrolls a target view.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/range.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets {

/// Where scroll bars lie (NewGUI, specification 18.15).
enum class ScrollBarStyle : std::uint8_t {
  from_look,  ///< As the look has them (ControlLook::scroll_bars_overlay()).
  legacy,     ///< Beside the content, always shown (Haiku's).
  /// Over the content, shown while it scrolls or the mouse is on them.
  overlay
};

/// How scroll bars look and behave, for all of them (Haiku's scroll_bar_info).
/// Haiku's defaults.
struct LIBNGUI_EXPORT ScrollBarInfo {
  /// The thumb shows the visible part.
  bool proportional = true;
  /// Two arrows at each end.
  bool double_arrows = false;
  /// The grip on the thumb.
  look::KnobStyle knob = look::KnobStyle::none;
  /// The smallest thumb at a 12 pixel font, 9 .. 50.
  std::int32_t min_knob_size = 15;
  /// NewGUI: over the content or beside it (18.15).
  ScrollBarStyle style = ScrollBarStyle::from_look;

  /// All fields equal.
  /// \param other The settings to compare with.
  /// \return Whether all fields are equal.
  bool operator==(const ScrollBarInfo& other) const = default;
};

/// The settings of scroll bars made from now on (Haiku's
/// get_scroll_bar_info()). Thread-safe.
/// \return A copy of the current settings.
LIBNGUI_EXPORT
ScrollBarInfo get_scroll_bar_info();

/// Changes the settings of scroll bars made from now on (Haiku's
/// set_scroll_bar_info()); invalid_argument if min_knob_size is not within 9
/// .. 50. Thread-safe.
/// \param info The new settings.
/// \return Nothing on success; ErrorCode::invalid_argument as above, the
/// settings then unchanged.
[[nodiscard]] LIBNGUI_EXPORT std::expected<void, Error> set_scroll_bar_info(
    const ScrollBarInfo& info);

/// A scroll bar (Haiku's BScrollBar): a value from a minimum to a maximum,
/// shown by a thumb between arrow buttons, that scrolls its target view.
/// Dragging the thumb, clicking the arrows (with Shift a large step) or the
/// empty area (a large step), holding them down (repeated after 300 ms, every
/// 25 ms) and the mouse wheel change it; the secondary button moves the thumb
/// where it is clicked. In an inactive window the bar takes no presses, but the
/// wheel and assistive technology still scroll: a desktop sends the wheel to
/// the window under the mouse, active or not.
///
/// Differences to Haiku: buttons repeat with a MessageRunner on the window's
/// clock (Clock::get_default()) instead of a thread of its own, so a repeat
/// needs the bar in a window; the mouse wheel over the bar is not passed on to
/// its parents as well. Sizes are pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT ScrollBar : public View {
 public:
  /// A scroll bar at \a frame for \a target (may be nullptr), following its
  /// parent's right or bottom side unless \a resizing_mode says otherwise.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name (Handler::name()).
  /// \param target The view it scrolls, not owned; may be nullptr.
  /// \param min The smallest value; as for set_range(), rounded, and an
  /// invalid range becomes 0 .. 0.
  /// \param max The largest value.
  /// \param direction Whether it scrolls horizontally or vertically.
  /// \param resizing_mode How it follows its parent's size; std::nullopt for
  /// the right side (vertical) or the bottom (horizontal), along the whole
  /// length (NewGUI: as the other views take one).
  /// \param flags What it asks of its window besides what it needs
  /// (ViewFlag::will_draw, full_update_on_resize and frame_events).
  ScrollBar(gfx::Rect frame, std::string_view name, View* target, float min,
            float max, layout::Orientation direction,
            std::optional<ResizingMode> resizing_mode = std::nullopt,
            ViewFlags flags = {});
  /// A scroll bar for a layout.
  /// \param name Its name (Handler::name()).
  /// \param target The view it scrolls, not owned; may be nullptr.
  /// \param min The smallest value; as for set_range(), rounded, and an
  /// invalid range becomes 0 .. 0.
  /// \param max The largest value.
  /// \param direction Whether it scrolls horizontally or vertically.
  /// \param flags What it asks of its window besides what it needs, as
  /// above.
  ScrollBar(std::string_view name, View* target, float min, float max,
            layout::Orientation direction, ViewFlags flags = {});
  /// Stops scrolling its target.
  ~ScrollBar() override;
  ScrollBar(const ScrollBar&) = delete;
  ScrollBar& operator=(const ScrollBar&) = delete;
  ScrollBar(ScrollBar&&) = delete;
  ScrollBar& operator=(ScrollBar&&) = delete;

  /// NewGUI: places the thumb for the window's look, which may have no arrows
  /// or lie over the content.
  void attached_to_window() override;
  /// Border, arrows, background and thumb.
  /// \param context The canvas, look and environment to draw with.
  void draw(look::DrawContext& context) override;
  /// Moves the thumb to the new size.
  /// \param width The new width of the frame, in logical pixels.
  /// \param height The new height of the frame, in logical pixels.
  void frame_resized(float width, float height) override;
  /// The mouse wheel and the repeat of a held button.
  /// \param message The message to handle; owned by the looper.
  void message_received(Message* message) override;
  /// Starts dragging the thumb or scrolling by a step.
  /// \param point The mouse position, in its coordinates.
  void mouse_down(gfx::Point point) override;
  /// Drags the thumb, or pauses a repeat outside its button.
  /// \param point The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the bar.
  /// \param drag_message The dragged message, or nullptr; not used.
  void mouse_moved(gfx::Point point, MouseTransit transit,
                   const Message* drag_message) override;
  /// Ends dragging or repeating.
  /// \param where The mouse position, in its coordinates.
  void mouse_up(gfx::Point where) override;
  /// NewGUI: ends dragging or repeating, as a release does; none reaches a
  /// view that left its window.
  void detached_from_window() override;
  /// Works only in an active window, as in Haiku. NewGUI: a window that
  /// becomes inactive ends dragging or repeating, as a release does.
  /// \param active true if the window became active, false if inactive.
  void window_activated(bool active) override;

  /// Sets the value, rounded and kept within the range, and calls
  /// value_changed().
  /// \param value The new value, in the target's coordinates (its scroll
  /// position along the bar).
  void set_value(float value);
  /// The value.
  /// \return The value, within the range.
  [[nodiscard]] float value() const;
  /// Hook: scrolls the target to \a new_value. It may remove the bar from its
  /// parent and destroy it (ADR-150), but not the target, whose own scrolling
  /// may be what changed the value.
  /// \param new_value The new value, the target's scroll position along the
  /// bar.
  virtual void value_changed(float new_value);

  /// The visible part of the target, 0 to 1; the size of a proportional thumb.
  /// \param value The visible part, 0 to 1; clamped to that range. NaN keeps
  /// the old proportion (ADR-138).
  void set_proportion(float value);
  /// The visible part of the target.
  /// \return The visible part, 0 to 1.
  [[nodiscard]] float proportion() const;

  /// The range of the value, rounded; invalid ranges become 0 .. 0.
  /// \param min The smallest value.
  /// \param max The largest value.
  void set_range(float min, float max);
  /// The range (NewGUI, ADR-141: Haiku's GetRange() writes two out-parameters).
  /// \return The smallest and the largest value.
  [[nodiscard]] Range<float> range() const;

  /// The steps of an arrow and of a page, rounded. A step that is NaN or
  /// infinite keeps its old value (ADR-138).
  /// \param small_step The step of an arrow (and of the wheel), in logical
  /// pixels.
  /// \param large_step The step of a page, in logical pixels.
  void set_steps(float small_step, float large_step);
  /// The steps; each pointer may be nullptr.
  /// \param small_step Receives the step of an arrow; may be nullptr.
  /// \param large_step Receives the step of a page; may be nullptr.
  void get_steps(float* small_step, float* large_step) const;

  /// The view it scrolls, or nullptr. A view has one scroll bar for each
  /// orientation (View::scroll_bar()): the bar of this orientation that
  /// scrolled \a target so far loses its target.
  /// \param target The view to scroll, not owned; nullptr for none.
  void set_target(View* target);
  /// The view of its window named \a target_name; nothing happens without a
  /// window or such a view.
  /// \param target_name The name of the view (View::find_view()).
  void set_target(std::string_view target_name);
  /// The view it scrolls.
  /// \return The target, not owned; nullptr if none.
  [[nodiscard]] View* target() const;

  /// Horizontal or vertical. A bar with a target becomes the target's scroll
  /// bar of the new orientation, in place of the one it has there.
  /// \param direction Whether it scrolls horizontally or vertically.
  void set_orientation(layout::Orientation direction);
  /// Horizontal or vertical.
  /// \return Whether it scrolls horizontally or vertically.
  [[nodiscard]] layout::Orientation orientation() const;

  /// Draws the border as focused (for a ScrollView).
  /// \param highlight true to draw the border as focused, false for normal.
  void set_border_highlighted(bool highlight);
  /// NewGUI: whether it lies over its content, shown only while it scrolls or
  /// the mouse is on it (18.15): the style of its ScrollBarInfo, or the look's.
  /// \return true for an overlay bar, false for one beside the content.
  [[nodiscard]] bool is_overlay() const;

  /// The look's scroll bar width across, the minimum along.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// Room for two arrows and two minimal thumbs.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Unlimited along the bar.
  /// \return The maximum size, in logical pixels; layout::size_unlimited
  /// along the bar.
  gfx::Size max_size() override;
  /// get_preferred_size().
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;

  // Accessibility

  /// Role scroll_bar: the value in its range, the small step; increment and
  /// decrement.
  /// \param info Receives the description.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::increment and AccessibleAction::decrement by the small
  /// step.
  /// \param action The action asked for.
  /// \param data What other actions need; passed on to View's.
  /// \return Nothing for increment and decrement; View's result for others.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 private:
  class Private;
  friend class Private;

  [[nodiscard]] bool arrows() const;
  void show_overlay();
  [[nodiscard]] float overlay_opacity() const;
  [[nodiscard]] bool double_arrows() const;
  void update_thumb_frame();
  [[nodiscard]] float value_for(gfx::Point where) const;
  [[nodiscard]] std::int32_t button_for(gfx::Point point) const;
  [[nodiscard]] gfx::Rect button_rect_for(std::int32_t button) const;
  void update_target_value(gfx::Point where);
  void draw_arrow_buttons(look::DrawContext& context, const gfx::Color& base,
                          look::ControlStateFlags flags) const;
  void draw_overlay(look::DrawContext& context, look::ControlStateFlags flags,
                    bool scrolling_enabled);
  void scroll_to_click(gfx::Point point);
  [[nodiscard]] float empty_area_step(gfx::Point point) const;
  void update_arrow_buttons();
  void repeat();
  void end_tracking();
  [[nodiscard]] ScrollBar*& registration_in(View& view) const;
  [[nodiscard]] gfx::Size minimum_size() const;

  float min_;
  float max_;
  float small_step_ = 1.0F;
  float large_step_ = 10.0F;
  float value_ = 0.0F;
  float proportion_ = 0.0F;
  View* target_ = nullptr;
  layout::Orientation orientation_;

  std::unique_ptr<Private> private_data_;
};

}  // namespace ngui::widgets
