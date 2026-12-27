// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Slider: picks a value by dragging a thumb along a bar.

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/range.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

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
/// bar_frame() and thumb_frame() cover the same pixels as in Haiku. The
/// constructors swap reversed limits (set_range() asserts and keeps the old
/// ones; Haiku kept them silently); Space and Enter do not set the value to 0
/// or 1 (Control::key_down()). Sizes are pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT Slider : public Control {
 public:
  /// A horizontal slider at \a frame from \a min_value to \a max_value.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label above the bar; empty for none.
  /// \param message The message it sends when the user lets go; the slider
  /// owns it. nullptr for none.
  /// \param min_value The lower limit.
  /// \param max_value The upper limit; below \a min_value the two are
  /// swapped.
  /// \param thumb_type The thumb's style.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  Slider(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message, std::int32_t min_value,
         std::int32_t max_value, ThumbStyle thumb_type = ThumbStyle::block,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::navigable | ViewFlag::will_draw |
                           ViewFlag::frame_events);
  /// A slider at \a frame in \a posture.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label above the bar; empty for none.
  /// \param message The message it sends when the user lets go; the slider
  /// owns it. nullptr for none.
  /// \param min_value The lower limit.
  /// \param max_value The upper limit; below \a min_value the two are
  /// swapped.
  /// \param posture Horizontal or vertical.
  /// \param thumb_type The thumb's style.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  Slider(gfx::Rect frame, std::string_view name, std::string_view label,
         std::unique_ptr<Message> message, std::int32_t min_value,
         std::int32_t max_value, layout::Orientation posture,
         ThumbStyle thumb_type = ThumbStyle::block,
         ResizingMode resizing_mode = follow_left_top,
         ViewFlags flags = ViewFlag::navigable | ViewFlag::will_draw |
                           ViewFlag::frame_events);
  /// A slider for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label above the bar; empty for none.
  /// \param message The message it sends when the user lets go; the slider
  /// owns it. nullptr for none.
  /// \param min_value The lower limit.
  /// \param max_value The upper limit; below \a min_value the two are
  /// swapped.
  /// \param posture Horizontal or vertical.
  /// \param thumb_type The thumb's style.
  /// \param flags What it asks of its window (flags()).
  Slider(std::string_view name, std::string_view label,
         std::unique_ptr<Message> message, std::int32_t min_value,
         std::int32_t max_value, layout::Orientation posture,
         ThumbStyle thumb_type = ThumbStyle::block,
         ViewFlags flags = ViewFlag::navigable | ViewFlag::will_draw |
                           ViewFlag::frame_events);

  /// Takes the panel colors, its preferred size and checks its value.
  void attached_to_window() override;
  /// Draws it anew.
  /// \param width The frame's new width, in logical pixels.
  /// \param height The frame's new height, in logical pixels.
  void frame_resized(float width, float height) override;
  /// Arrows, Home and End move the value; other keys go on as in View
  /// (NewGUI: Space and Enter do not set the value to 0 or 1).
  /// \param bytes The typed text, UTF-8; possibly empty.
  void key_down(std::string_view bytes) override;
  /// Sends the message after a key moved the value.
  /// \param bytes The text of the key, UTF-8; possibly empty.
  void key_up(std::string_view bytes) override;
  /// NewGUI: msg_colors_updated gives the default bar the application's new
  /// colors; then as Control's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Moves the thumb there and follows the mouse.
  /// \param point The mouse position, in its coordinates.
  void mouse_down(gfx::Point point) override;
  /// Sends the message if the value changed.
  /// \param point The mouse position, in its coordinates.
  void mouse_up(gfx::Point point) override;
  /// Moves the thumb while following the mouse.
  /// \param point The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, owned by the toolkit and valid
  /// during the call; nullptr if nothing is dragged.
  void mouse_moved(gfx::Point point, MouseTransit transit,
                   const Message* drag_message) override;

  /// Sets the label above the bar.
  /// \param label The new label; empty for none.
  void set_label(std::string_view label) override;
  /// Labels at both ends; empty for none.
  /// \param min_label The label at the minimum; empty for none.
  /// \param max_label The label at the maximum; empty for none.
  virtual void set_limit_labels(std::string_view min_label,
                                std::string_view max_label);
  /// The label at the minimum.
  /// \return The label; empty if none was set.
  [[nodiscard]] const std::string& min_limit_label() const;
  /// The label at the maximum.
  /// \return The label; empty if none was set.
  [[nodiscard]] const std::string& max_limit_label() const;

  /// Sets the value, kept within the limits.
  /// \param value The new value; clamped to the limits.
  void set_value(std::int32_t value) override;
  /// The value for the thumb at \a location.
  /// \param location The point, in the slider's coordinates; only x counts
  /// for a horizontal slider, only y for a vertical one.
  /// \return The value, within the limits.
  [[nodiscard]] virtual std::int32_t value_for_point(gfx::Point location) const;
  /// Sets the value from 0 (minimum) to 1 (maximum).
  /// \param position The position; below 0 gives the minimum, above 1 the
  /// maximum, NaN keeps the value.
  virtual void set_position(float position);
  /// The value from 0 to 1.
  /// \return The position of the value between the limits, from 0 to 1.
  [[nodiscard]] float position() const;
  /// The range of the value (NewGUI, ADR-141: Haiku's GetLimits() writes two
  /// out-parameters).
  /// \return The lower and the upper limit, both inclusive.
  [[nodiscard]] Range<std::int32_t> range() const;
  /// Sets the range; the value is clamped to it and the slider drawn anew,
  /// without a message. A reversed range is a programming error (ADR-141):
  /// asserted, and the old range stays (NewGUI: set_limits() before).
  /// \param minimum The new lower limit, at most \a maximum.
  /// \param maximum The new upper limit.
  virtual void set_range(std::int32_t minimum, std::int32_t maximum);

  /// draw_slider().
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Bar, hash marks, thumb, focus mark and text.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_slider(look::DrawContext& context);
  /// The bar, filled up to the value.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_bar(look::DrawContext& context);
  /// The hash marks.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_hash_marks(look::DrawContext& context);
  /// The thumb in its style.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_thumb(look::DrawContext& context);
  /// The focus mark on the thumb.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_focus_mark(look::DrawContext& context);
  /// The label, the update text and the limit labels.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_text(look::DrawContext& context);

  /// A text for the current value; empty by default.
  /// \return The text shown for value(); empty for none.
  [[nodiscard]] virtual std::string update_text() const;
  /// update_text() changed: draws it anew.
  void update_text_changed();

  /// Where the bar is.
  /// \return The bar's rectangle, in the slider's coordinates.
  [[nodiscard]] virtual gfx::Rect bar_frame() const;
  /// Where the hash marks are.
  /// \return The hash marks' rectangle, in the slider's coordinates.
  [[nodiscard]] virtual gfx::Rect hash_marks_frame() const;
  /// Where the thumb is.
  /// \return The thumb's rectangle, in the slider's coordinates.
  [[nodiscard]] virtual gfx::Rect thumb_frame() const;

  /// The preferred size, never smaller than its current length (as Haiku's, for
  /// compatibility).
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;

  /// The message sent while the value changes.
  /// \param message The modification message, taken over; nullptr for none.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  /// \return The message, owned by the slider; nullptr if none is set.
  [[nodiscard]] Message* modification_message();
  /// As above, for a control that is only read (ADR-162).
  /// \return The message, owned by the slider; nullptr if none is set.
  [[nodiscard]] const Message* modification_message() const;

  /// Kept for ported code (10 ms to 1 s); the mouse is followed by events.
  /// \param snooze_time The amount in microseconds; clamped to 10000 to
  /// 1000000.
  virtual void set_snooze_amount(std::int32_t snooze_time);
  /// The snooze amount.
  /// \return The amount in microseconds; 20000 by default.
  [[nodiscard]] std::int32_t snooze_amount() const;

  /// How far an arrow key moves the value.
  /// \param value The step of an arrow key, in units of the value.
  virtual void set_key_increment_value(std::int32_t value);
  /// How far an arrow key moves the value.
  /// \return The step of an arrow key; 1 by default.
  [[nodiscard]] std::int32_t key_increment_value() const;

  /// The number of hash marks.
  /// \param count The number of hash marks; a negative number is 0. At most
  /// one mark is drawn for each pixel along the bar (and never more than
  /// 65536), however many are set.
  virtual void set_hash_mark_count(std::int32_t count);
  /// The number of hash marks.
  /// \return The number of hash marks; 0 by default.
  [[nodiscard]] std::int32_t hash_mark_count() const;
  /// On which sides the hash marks are.
  /// \param where The sides of the bar the hash marks are drawn on.
  virtual void set_hash_marks(HashMarkLocation where);
  /// On which sides the hash marks are.
  /// \return The sides; none by default.
  [[nodiscard]] HashMarkLocation hash_marks() const;

  /// Block or triangle thumb.
  /// \param style The thumb's style.
  virtual void set_style(ThumbStyle style);
  /// The thumb style.
  /// \return The thumb's style.
  [[nodiscard]] ThumbStyle style() const;

  /// The color of the bar.
  /// \param color The bar's color.
  virtual void set_bar_color(gfx::Color color);
  /// The color of the bar.
  /// \return The bar's color.
  [[nodiscard]] gfx::Color bar_color() const;
  /// Fills the bar up to the value in \a color.
  /// \param use_fill true to fill the bar up to the value, false not to.
  /// \param color The fill color; nullptr keeps the one set before.
  virtual void use_fill_color(bool use_fill, const gfx::Color* color = nullptr);
  /// Whether a fill color is used; stores it in \a color.
  /// \param color Receives the fill color if one is used; may be nullptr.
  /// \return true if the bar is filled up to the value.
  bool fill_color(gfx::Color* color) const;

  /// Horizontal or vertical.
  /// \return The orientation of the bar.
  [[nodiscard]] layout::Orientation orientation() const;
  /// Makes it horizontal or vertical.
  /// \param posture The new orientation of the bar.
  virtual void set_orientation(layout::Orientation posture);

  /// The thickness of the bar (6 by default).
  /// \return The thickness, in logical pixels.
  [[nodiscard]] float bar_thickness() const;
  /// Sets the thickness, at least 1, rounded.
  /// \param thickness The thickness, in logical pixels; one that is no finite
  /// number keeps the thickness.
  virtual void set_bar_thickness(float thickness);

  /// The width of update_text() at the maximum.
  /// \return The width, in logical pixels.
  virtual float max_update_text_width();

  /// Room for the bar, the labels and the texts.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Unlimited along the bar.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// At least 101 along the bar.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;

  // Accessibility

  /// Role slider: the value with its limits, the key increment as step,
  /// update_text() as text; increment, decrement and set_value instead of
  /// click.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::increment and AccessibleAction::decrement as the arrow
  /// keys do, AccessibleAction::set_value ("number") as set_value() and
  /// invoke().
  /// \param action The action asked for.
  /// \param data What the action needs: the double "number" for set_value,
  /// rounded and clamped; unused by the others.
  /// \return Nothing on success; ErrorCode::not_supported while disabled,
  /// ErrorCode::invalid_argument for set_value without "number", else
  /// View's errors.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  /// Drops the cached minimum size.
  /// \param descendants Whether the descendants' layouts became invalid too.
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
  // where the thumb was when the mouse was pressed
  gfx::Point initial_location_ = {0, 0};
  // a key moved the value since the last key was released
  bool moved_by_key_ = false;
  bool thumb_hover_ = false;  // the mouse is over the thumb

  layout::Orientation orientation_;
  float bar_thickness_ = 6.0F;

  // Haiku's size convention (pixels - 1)
  gfx::Size min_size_ = {-1, -1};
  float max_update_text_width_ = -1.0F;
};

}  // namespace ngui::widgets
