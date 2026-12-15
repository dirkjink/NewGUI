/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Alert: a modal window with a text and up to three buttons.

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/messenger.hpp>
#include <libngui/window.hpp>

namespace ngui::gfx {
class Bitmap;
}  // namespace ngui::gfx

namespace ngui::layout {
class GroupLayout;
}  // namespace ngui::layout

namespace ngui::widgets {

class Button;
class TextView;

/// What an alert is about (Haiku's alert_type).
enum class AlertType : std::uint8_t {
  empty,    ///< B_EMPTY_ALERT
  info,     ///< B_INFO_ALERT
  idea,     ///< B_IDEA_ALERT
  warning,  ///< B_WARNING_ALERT
  stop      ///< B_STOP_ALERT
};

/// How the buttons of an alert are spaced (Haiku's button_spacing).
enum class ButtonSpacing : std::uint8_t {
  even,   ///< B_EVEN_SPACING
  offset  ///< B_OFFSET_SPACING: the first button apart from the others.
};

/// A modal window with a text and up to three buttons (Haiku's BAlert, module
/// W6): the buttons sit at the bottom right, the last one is the default
/// button; a key given to a button presses it. go() shows it; it closes when a
/// button is pressed, which it reports with the button's index ("which", 0 for
/// the first).
///
/// Differences to Haiku: Go() is asynchronous only, as NewGUI's
/// PopUpMenu::go(): it shows the alert and returns at once, the result arrives
/// through the invoker's message or a callback (Haiku's blocking go() returned
/// the index). It is static, as the alert is handed to its thread. The type
/// icons are NewGUI's own SVG icons, drawn by the VectorIconRenderer (none
/// without one) and anew for the window's scale. No sound, no archiving and
/// scripting. The alert is modal to the application (WindowFeel::modal_app).
class LIBNGUI_EXPORT Alert : public Window {
 public:
  /// An empty info alert, buttons as wide as the widest.
  Alert();
  /// An alert with \a text and the buttons that have a label.
  Alert(std::string_view title, std::string_view text, std::string_view button1,
        std::string_view button2 = {}, std::string_view button3 = {},
        ButtonWidth width = ButtonWidth::as_usual,
        AlertType type = AlertType::info);
  /// The same with the buttons' \a spacing.
  Alert(std::string_view title, std::string_view text, std::string_view button1,
        std::string_view button2, std::string_view button3, ButtonWidth width,
        ButtonSpacing spacing, AlertType type = AlertType::info);

  /// What it is about.
  AlertType type() const;
  /// What it is about; its icon, unless set_icon() gave one.
  void set_type(AlertType type);
  /// The icon left of the text instead of the type's (Haiku took ownership of
  /// the pointer); nullptr brings the type's back.
  void set_icon(std::unique_ptr<gfx::Bitmap> bitmap);
  /// The icon, once shown: set_icon()'s or the type's; nullptr if none (no type
  /// icon without a VectorIconRenderer).
  gfx::Bitmap* icon() const;
  /// Its text.
  void set_text(std::string_view text) const;
  /// How its buttons are spaced (before go()).
  void set_button_spacing(ButtonSpacing spacing);
  /// How wide its buttons are (before go()).
  void set_button_width(ButtonWidth width);
  /// \a key presses button \a button_index, e.g. keys::escape for "Cancel".
  void set_shortcut(std::int32_t button_index, char key);
  /// The key of a button, 0 if none.
  char shortcut(std::int32_t button_index) const;

  /// Shows \a alert (in front of the window whose thread calls) and returns at
  /// once; when a button is pressed, \a invoker's message goes out with its
  /// index in "which". invalid_argument without buttons.
  static std::expected<Messenger, Error> go(
      std::unique_ptr<Alert> alert, std::unique_ptr<Invoker> invoker = nullptr);
  /// The same with a callback; \a done runs on the alert's thread, so send a
  /// message to reach a window.
  static std::expected<Messenger, Error> go(
      std::unique_ptr<Alert> alert,
      std::function<void(std::int32_t which)> done);

  /// A button pressed: reports it and quits.
  void message_received(Message* message) override;

  /// Adds a button, which becomes the default button.
  void add_button(std::string_view label, char key = 0);
  /// The number of buttons.
  std::int32_t count_buttons() const;
  /// Button \a index, or nullptr.
  Button* button_at(std::int32_t index) const;
  /// The view that shows the text.
  TextView* text_view() const;

  /// Where an alert of that size goes on the screen: centered, a quarter down.
  static gfx::Point alert_position(float width, float height);

  /// Role alert, its text as description.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  class KeyFilter;

  void init(std::string_view text, std::string_view button1,
            std::string_view button2, std::string_view button3,
            ButtonWidth width, ButtonSpacing spacing, AlertType type);
  static std::unique_ptr<Button> create_button(std::int32_t which,
                                               std::string_view label);
  void create_type_icon();
  void prepare(const gfx::Rect* parent_frame);
  gfx::Point position_in(const gfx::Rect& frame) const;
  static std::expected<Messenger, Error> show_alert(
      std::unique_ptr<Alert> alert);

  View* icon_view_ = nullptr;
  TextView* text_view_ = nullptr;
  layout::GroupLayout* button_layout_ = nullptr;
  std::vector<Button*> buttons_;
  std::vector<char> keys_;
  AlertType type_ = AlertType::info;
  ButtonSpacing button_spacing_ = ButtonSpacing::even;
  ButtonWidth button_width_ = ButtonWidth::as_usual;
  std::unique_ptr<Invoker> invoker_;
  std::function<void(std::int32_t)> done_;
  bool reported_ = false;
};

}  // namespace ngui::widgets
