/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

/*! A gauge of how much of something is done (Haiku's BStatusBar): a bar
    filled from 0 up to max_value(), with a label and a text on the left and
    a trailing text and label on the right above it. It also takes
    msg_update_status_bar and msg_reset_status_bar messages.

    Differences to Haiku: strings instead of `const char*` (update() keeps a
    text for std::nullopt, as Haiku for NULL); the bar color follows the
    palette until set_bar_color() is called, so there is no B_COLORS_UPDATED;
    the view color stays unset and the text and the bar use the parent's
    view color as background. Sizes are pixel counts, one more than Haiku's.
*/
class LIBNGUI_EXPORT StatusBar : public View {
 public:
  StatusBar(gfx::Rect frame, std::string_view name, std::string_view label = {},
            std::string_view trailing_label = {});
  /*!< A status bar at \a frame; it always has room
       for the texts, as in BeOS. */
  StatusBar(std::string_view name, std::string_view label = {},
            std::string_view trailing_label = {});
  /*!< A status bar for a layout. */
  ~StatusBar() override;
  /*!< Destroys the status bar. */

  void attached_to_window() override;
  /*!< Takes its preferred height. */
  void frame_resized(float width, float height) override;
  /*!< Draws it anew. */
  void draw(look::DrawContext& context) override;
  /*!< The texts, shortened to fit, and the bar. */
  void message_received(Message* message) override;
  /*!< msg_update_status_bar and msg_reset_status_bar. */

  virtual void set_bar_color(gfx::Color color);
  /*!< A bar color of its own instead of the palette's. */
  virtual void set_bar_height(float height);
  /*!< The height of the bar. */

  virtual void set_text(std::string_view text);
  /*!< The text after the label. */
  virtual void set_trailing_text(std::string_view text);
  /*!< The text before the trailing label. */
  virtual void set_max_value(float max);
  /*!< The value of a full bar (100 by default); does
       not draw anew, as in BeOS. */

  virtual void update(
      float delta, std::optional<std::string_view> text = std::nullopt,
      std::optional<std::string_view> trailing_text = std::nullopt);
  /*!< Adds \a delta to the value; the texts stay for
       std::nullopt. */
  virtual void reset(std::string_view label = {},
                     std::string_view trailing_label = {});
  /*!< New labels, no texts, value 0 of 100. */
  virtual void set_to(float value, std::string_view text = {},
                      std::string_view trailing_text = {});
  /*!< Sets the value (kept in 0 .. max_value()) and the
       texts. */

  float current_value() const;
  /*!< The value. */
  float max_value() const;
  /*!< The value of a full bar. */
  gfx::Color bar_color() const;
  /*!< Its own bar color, or the palette's. */
  float bar_height() const;
  /*!< The height of the bar; by default the height of
       the text plus 5. */

  const std::string& text() const;
  /*!< The text after the label. */
  const std::string& trailing_text() const;
  /*!< The text before the trailing label. */
  const std::string& label() const;
  /*!< The label on the left. */
  const std::string& trailing_label() const;
  /*!< The label on the right. */

  void get_preferred_size(float* width, float* height) override;
  /*!< Room for all texts and the bar. */
  gfx::Size min_size() override;
  /*!< The preferred size. */
  gfx::Size max_size() override;
  /*!< Unlimited width, the preferred height. */
  gfx::Size preferred_size() override;
  /*!< Room for all texts and the bar. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role progress_indicator: its label as name, its text
       as value, the value from 0 to max_value(). */

 private:
  void set_text_data(std::string& text, std::string_view source);
  gfx::Rect compute_bar_frame() const;
  float bar_position(const gfx::Rect& bar_frame) const;
  bool has_text() const;
  gfx::Color background(const look::DrawContext& context) const;

  std::string label_;
  std::string trailing_label_;
  std::string text_;
  std::string trailing_text_;
  float max_ = 100.0f;
  float current_ = 0.0f;
  mutable float bar_height_ = -1.0f;
  std::optional<gfx::Color> bar_color_;
  bool custom_bar_height_ = false;
};

}  // namespace ngui::widgets
