/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief StatusBar: a gauge of how much of something is done.

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/view.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// A gauge of how much of something is done (Haiku's BStatusBar): a bar filled
/// from 0 up to max_value(), with a label and a text on the left and a trailing
/// text and label on the right above it. It also takes msg_update_status_bar
/// and msg_reset_status_bar messages.
///
/// Differences to Haiku: strings instead of `const char*` (update() keeps a
/// text for std::nullopt, as Haiku for NULL); the bar color follows the palette
/// until set_bar_color() is called, so there is no B_COLORS_UPDATED; the view
/// color stays unset and the text and the bar use the parent's view color as
/// background. Sizes are pixel counts, one more than Haiku's.
class LIBNGUI_EXPORT StatusBar : public View {
 public:
  /// A status bar at \a frame; it always has room for the texts, as in BeOS.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label on the left; empty for none.
  /// \param trailing_label The label on the right; empty for none.
  StatusBar(gfx::Rect frame, std::string_view name, std::string_view label = {},
            std::string_view trailing_label = {});
  /// A status bar for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label on the left; empty for none.
  /// \param trailing_label The label on the right; empty for none.
  explicit StatusBar(std::string_view name, std::string_view label = {},
                     std::string_view trailing_label = {});

  /// Takes its preferred height.
  void attached_to_window() override;
  /// Draws it anew.
  /// \param width The frame's new width, in logical pixels.
  /// \param height The frame's new height, in logical pixels.
  void frame_resized(float width, float height) override;
  /// The texts, shortened to fit, and the bar.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// msg_update_status_bar and msg_reset_status_bar.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;

  /// A bar color of its own instead of the palette's.
  /// \param color The bar's color; it no longer follows the palette.
  virtual void set_bar_color(gfx::Color color);
  /// The height of the bar.
  /// \param height The bar's height, in logical pixels; without a layout the
  /// status bar takes its new preferred height. A height that is no finite
  /// number keeps the height.
  virtual void set_bar_height(float height);

  /// The text after the label.
  /// \param string The new text; empty for none.
  virtual void set_text(std::string_view string);
  /// The text before the trailing label.
  /// \param string The new trailing text; empty for none.
  virtual void set_trailing_text(std::string_view string);
  /// The value of a full bar (100 by default); does not draw anew, as in BeOS.
  /// NewGUI: a value above it is lowered to it.
  /// \param max The value of a full bar; a negative one (or NaN) is 0.
  virtual void set_max_value(float max);

  /// Adds \a delta to the value; the texts stay for std::nullopt.
  /// \param delta What to add to the value; the sum is kept in 0 ..
  /// max_value(), NaN keeps the value.
  /// \param text The new text; std::nullopt keeps the current one.
  /// \param trailing_text The new trailing text; std::nullopt keeps the
  /// current one.
  virtual void update(
      float delta, std::optional<std::string_view> text = std::nullopt,
      std::optional<std::string_view> trailing_text = std::nullopt);
  /// New labels, no texts, value 0 of 100.
  /// \param label The new label on the left; empty for none.
  /// \param trailing_label The new label on the right; empty for none.
  virtual void reset(std::string_view label = {},
                     std::string_view trailing_label = {});
  /// Sets the value (kept in 0 .. max_value()) and the texts.
  /// \param value The new value; NaN keeps the value, the texts are set.
  /// \param text The new text; empty for none.
  /// \param trailing_text The new trailing text; empty for none.
  virtual void set_to(float value, std::string_view text = {},
                      std::string_view trailing_text = {});

  /// The value.
  /// \return The value, from 0 to max_value().
  [[nodiscard]] float current_value() const;
  /// The value of a full bar.
  /// \return The maximum; 100 by default.
  [[nodiscard]] float max_value() const;
  /// Its own bar color, or the palette's.
  /// \return The bar's color.
  [[nodiscard]] gfx::Color bar_color() const;
  /// The height of the bar; by default the height of the text plus 5.
  /// \return The height, in logical pixels, rounded up.
  [[nodiscard]] float bar_height() const;

  /// The text after the label.
  /// \return The text; empty if none is set.
  [[nodiscard]] const std::string& text() const;
  /// The text before the trailing label.
  /// \return The trailing text; empty if none is set.
  [[nodiscard]] const std::string& trailing_text() const;
  /// The label on the left.
  /// \return The label; empty if none is set.
  [[nodiscard]] const std::string& label() const;
  /// The label on the right.
  /// \return The trailing label; empty if none is set.
  [[nodiscard]] const std::string& trailing_label() const;

  /// Room for all texts and the bar.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// The preferred size.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Unlimited width, the preferred height.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// Room for all texts and the bar.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;

  // Accessibility

  /// Role progress_indicator: its label as name, its text as value, the value
  /// from 0 to max_value().
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void set_text_data(std::string& text, std::string_view source);
  [[nodiscard]] gfx::Rect compute_bar_frame() const;
  [[nodiscard]] float bar_position(const gfx::Rect& bar_frame) const;
  [[nodiscard]] bool has_text() const;
  [[nodiscard]] gfx::Color background(const look::DrawContext& context) const;

  std::string label_;
  std::string trailing_label_;
  std::string text_;
  std::string trailing_text_;
  float max_ = 100.0F;
  float current_ = 0.0F;
  // set_bar_height(); none for the height of the label
  std::optional<float> bar_height_;
  std::optional<gfx::Color> bar_color_;
};

}  // namespace ngui::widgets
