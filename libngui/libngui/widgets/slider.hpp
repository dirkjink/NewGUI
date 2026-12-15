/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Slider: picks a value by dragging a thumb along a bar.

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/// The thumb of a slider (Haiku's thumb_style).
enum class ThumbStyle : std::uint8_t {
  block,    ///< B_BLOCK_THUMB
  triangle  ///< B_TRIANGLE_THUMB
};

/// A value between two limits chosen with a thumb on a bar (Haiku's BSlider),
/// horizontal or vertical, with a label, limit labels, a text that follows the
/// value (update_text()), hash marks and a fill color. It sends its
/// modification message while the thumb moves and its message when the user
/// lets go; the arrow keys, Home and End move it as well.
///
/// Differences to Haiku: the mouse is always followed asynchronously; the
/// drawing hooks get the DrawContext (Haiku's draw on the view); no off-screen
/// view, no icons; update_text() returns a string, empty for none. The geometry
/// is Haiku's, computed with inclusive rectangles and given out half-open:
/// bar_frame() and thumb_frame() cover the same pixels as in Haiku. Sizes are
/// pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT Slider : public Control {
 public:
  /// A horizontal slider at \a frame from \a min_value to \a max_value.
  Slider(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message, std::int32_t min_value,
         std::int32_t max_value, ThumbStyle thumb_type = ThumbStyle::block,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::navigable | ViewFlag::will_draw |
                           ViewFlag::frame_events);
  /// A slider at \a frame in \a posture.
  Slider(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message, std::int32_t min_value,
         std::int32_t max_value, layout::Orientation posture,
         ThumbStyle thumb_type = ThumbStyle::block,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::navigable | ViewFlag::will_draw |
                           ViewFlag::frame_events);
  /// A slider for a layout.
  Slider(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message, std::int32_t min_value,
         std::int32_t max_value, layout::Orientation posture,
         ThumbStyle thumb_type = ThumbStyle::block,
         ViewFlags flags = ViewFlag::navigable | ViewFlag::will_draw |
                           ViewFlag::frame_events);

  /// Takes the panel colors, its preferred size and checks its value.
  void attached_to_window() override;
  /// Draws it anew.
  void frame_resized(float width, float height) override;
  /// Arrows, Home and End move the value.
  void key_down(std::string_view bytes) override;
  /// Sends the message after a key moved the value.
  void key_up(std::string_view bytes) override;
  /// NewGUI: msg_colors_updated gives the default bar the application's new
  /// colors; then as Control's.
  void message_received(Message* message) override;
  /// Moves the thumb there and follows the mouse.
  void mouse_down(gfx::Point point) override;
  /// Sends the message if the value changed.
  void mouse_up(gfx::Point point) override;
  /// Moves the thumb while following the mouse.
  void mouse_moved(gfx::Point point, MouseTransit transit,
                   const Message* drag_message) override;

  /// Sets the label above the bar.
  void set_label(std::string_view label) override;
  /// Labels at both ends; empty for none.
  virtual void set_limit_labels(std::string_view min_label,
                                std::string_view max_label);
  /// The label at the minimum.
  [[nodiscard]] const std::string& min_limit_label() const;
  /// The label at the maximum.
  [[nodiscard]] const std::string& max_limit_label() const;

  /// Sets the value, kept within the limits.
  void set_value(std::int32_t value) override;
  /// The value for the thumb at \a location.
  [[nodiscard]] virtual std::int32_t value_for_point(gfx::Point location) const;
  /// Sets the value from 0 (minimum) to 1 (maximum).
  virtual void set_position(float position);
  /// The value from 0 to 1.
  [[nodiscard]] float position() const;
  /// The limits; each pointer may be nullptr.
  void get_limits(std::int32_t* minimum, std::int32_t* maximum) const;
  /// Sets the limits (ignored if minimum > maximum).
  virtual void set_limits(std::int32_t minimum, std::int32_t maximum);

  /// draw_slider().
  void draw(look::DrawContext& context) override;
  /// Bar, hash marks, thumb, focus mark and text.
  virtual void draw_slider(look::DrawContext& context);
  /// The bar, filled up to the value.
  virtual void draw_bar(look::DrawContext& context);
  /// The hash marks.
  virtual void draw_hash_marks(look::DrawContext& context);
  /// The thumb in its style.
  virtual void draw_thumb(look::DrawContext& context);
  /// The focus mark on the thumb.
  virtual void draw_focus_mark(look::DrawContext& context);
  /// The label, the update text and the limit labels.
  virtual void draw_text(look::DrawContext& context);

  /// A text for the current value; empty by default.
  [[nodiscard]] virtual std::string update_text() const;
  /// update_text() changed: draws it anew.
  void update_text_changed();

  /// Where the bar is.
  [[nodiscard]] virtual gfx::Rect bar_frame() const;
  /// Where the hash marks are.
  [[nodiscard]] virtual gfx::Rect hash_marks_frame() const;
  /// Where the thumb is.
  [[nodiscard]] virtual gfx::Rect thumb_frame() const;

  /// The preferred size, never smaller than its current length (as Haiku's, for
  /// compatibility).
  void get_preferred_size(float* width, float* height) override;

  /// The message sent while the value changes.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  [[nodiscard]] Message* modification_message() const;

  /// Kept for ported code (10 ms to 1 s); the mouse is followed by events.
  virtual void set_snooze_amount(std::int32_t snooze_time);
  /// The snooze amount.
  [[nodiscard]] std::int32_t snooze_amount() const;

  /// How far an arrow key moves the value.
  virtual void set_key_increment_value(std::int32_t value);
  /// How far an arrow key moves the value.
  [[nodiscard]] std::int32_t key_increment_value() const;

  /// The number of hash marks.
  virtual void set_hash_mark_count(std::int32_t count);
  /// The number of hash marks.
  [[nodiscard]] std::int32_t hash_mark_count() const;
  /// On which sides the hash marks are.
  virtual void set_hash_marks(HashMarkLocation where);
  /// On which sides the hash marks are.
  [[nodiscard]] HashMarkLocation hash_marks() const;

  /// Block or triangle thumb.
  virtual void set_style(ThumbStyle style);
  /// The thumb style.
  [[nodiscard]] ThumbStyle style() const;

  /// The color of the bar.
  virtual void set_bar_color(gfx::Color color);
  /// The color of the bar.
  [[nodiscard]] gfx::Color bar_color() const;
  /// Fills the bar up to the value in \a color.
  virtual void use_fill_color(bool use_fill, const gfx::Color* color = nullptr);
  /// Whether a fill color is used; stores it in \a color.
  bool fill_color(gfx::Color* color) const;

  /// Horizontal or vertical.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Makes it horizontal or vertical.
  virtual void set_orientation(layout::Orientation posture);

  /// The thickness of the bar (6 by default).
  [[nodiscard]] float bar_thickness() const;
  /// Sets the thickness, at least 1, rounded.
  virtual void set_bar_thickness(float thickness);

  /// The width of update_text() at the maximum.
  virtual float max_update_text_width();

  /// Room for the bar, the labels and the texts.
  gfx::Size min_size() override;
  /// Unlimited along the bar.
  gfx::Size max_size() override;
  /// At least 101 along the bar.
  gfx::Size preferred_size() override;

  // Accessibility

  /// Role slider: the value with its limits, the key increment as step,
  /// update_text() as text; increment, decrement and set_value instead of
  /// click.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Increment and Decrement as the arrow keys do, SetValue ("number") as
  /// set_value() and invoke().
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  /// Drops the cached minimum size.
  void layout_invalidated(bool descendants) override;

 private:
  void draw_block_thumb(look::DrawContext& context);
  void draw_triangle_thumb(look::DrawContext& context);

  [[nodiscard]] gfx::Point location() const;
  void set_location_for_value(std::int32_t value);

  [[nodiscard]] std::optional<gfx::Size> look_thumb_size() const;
  [[nodiscard]] float min_position() const;
  [[nodiscard]] float max_position() const;
  bool constrain_point(gfx::Point& point, gfx::Point compare) const;

  gfx::Size validate_min_size();
  [[nodiscard]] gfx::Size horizontal_min_size(
      const text::FontHeight& font_height, bool has_label) const;
  [[nodiscard]] gfx::Size vertical_min_size(const text::FontHeight& font_height,
                                            bool has_label) const;

  void init_bar_color();
  void init_object();

  std::unique_ptr<Message> modification_message_;
  std::int32_t snooze_amount_ = 20000;

  gfx::Color bar_color_{};
  gfx::Color fill_color_{};
  bool use_fill_color_ = false;
  bool default_bar_color_ = true;

  std::string min_limit_label_;
  std::string max_limit_label_;
  std::string update_text_;

  std::int32_t min_value_;
  std::int32_t max_value_;
  std::int32_t key_increment_value_ = 1;

  std::int32_t hash_mark_count_ = 0;
  HashMarkLocation hash_marks_ = HashMarkLocation::none;

  ThumbStyle style_;

  gfx::Point location_ = {0, 0};
  gfx::Point initial_location_ = {0, 0};

  layout::Orientation orientation_;
  float bar_thickness_ = 6.0F;

  gfx::Size min_size_ = {-1, -1};
  // Haiku's size convention (pixels - 1)
  float max_update_text_width_ = -1.0F;
};

}  // namespace ngui::widgets
