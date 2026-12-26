// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Alert: a modal window with a text and up to three buttons.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/messenger.hpp>
#include <libngui/window.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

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

/// A modal window with a text and up to three buttons (Haiku's BAlert):
/// the buttons sit at the bottom right, the last one is the default
/// button; a key given to a button presses it. go() shows it; it closes when a
/// button is pressed, which it reports with the button's index ("which", 0 for
/// the first).
///
/// Differences to Haiku: go() is asynchronous only, as
/// PopUpMenu::go(): it shows the alert and returns at once, the result arrives
/// through the invoker's message or a callback (Haiku's blocking go() returned
/// the index). It is static, as the alert is handed to its thread. The type
/// icons are NewGUI's own SVG icons, drawn by the VectorIconRenderer (none
/// without one) and anew for the window's scale. go() plays the cue of the
/// type, whoever opens the alert (ngui::sound): notice for info and idea,
/// warning, error for stop, none for empty. No archiving and scripting. The
/// alert is modal to the application (WindowFeel::modal_app).
class LIBNGUI_EXPORT Alert : public Window {
 public:
  /// An empty info alert, buttons as wide as the widest.
  Alert();
  /// An alert with \a text and the buttons that have a label.
  /// \param title The window title.
  /// \param text The text it shows.
  /// \param button1 The first button's label; empty for none.
  /// \param button2 The second button's label; empty for none.
  /// \param button3 The third button's label; empty for none.
  /// \param width How wide the buttons are.
  /// \param type What it is about; it chooses the icon.
  Alert(std::string_view title, std::string_view text, std::string_view button1,
        std::string_view button2 = {}, std::string_view button3 = {},
        ButtonWidth width = ButtonWidth::as_usual,
        AlertType type = AlertType::info);
  /// The same with the buttons' \a spacing.
  /// \param title The window title.
  /// \param text The text it shows.
  /// \param button1 The first button's label; empty for none.
  /// \param button2 The second button's label; empty for none.
  /// \param button3 The third button's label; empty for none.
  /// \param width How wide the buttons are.
  /// \param spacing How the buttons are spaced.
  /// \param type What it is about; it chooses the icon.
  Alert(std::string_view title, std::string_view text, std::string_view button1,
        std::string_view button2, std::string_view button3, ButtonWidth width,
        ButtonSpacing spacing, AlertType type = AlertType::info);

  /// What it is about.
  /// \return What it is about; AlertType::info by default.
  // The alert's kind, not the window's, whose type() stays reachable.
  // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
  [[nodiscard]] AlertType type() const;
  /// What it is about; its icon, unless set_icon() gave one.
  /// \param type What it is about.
  void set_type(AlertType type);
  /// The icon left of the text instead of the type's (Haiku took ownership of
  /// the pointer); nullptr brings the type's back.
  /// \param bitmap The icon, taken over by the alert. nullptr brings the
  /// type's icon back.
  /// \return The icon an earlier set_icon() gave, now the caller's (NewGUI);
  /// nullptr if the alert showed its type's icon or none.
  [[nodiscard]] std::unique_ptr<gfx::Bitmap> set_icon(
      std::unique_ptr<gfx::Bitmap> bitmap);
  /// The icon, once shown: set_icon()'s or the type's; nullptr if none (no type
  /// icon without a VectorIconRenderer).
  /// \return The icon, owned by the alert; nullptr if there is none.
  [[nodiscard]] gfx::Bitmap* icon();
  /// As above, for a alert that is only read (ADR-162).
  /// \return The icon, owned by the alert; nullptr if there is none.
  [[nodiscard]] const gfx::Bitmap* icon() const;
  /// Its text (NewGUI: not const, as Haiku's is: it changes the alert).
  /// \param text The text it shows.
  void set_text(std::string_view text);
  /// How its buttons are spaced (before go()).
  /// \param spacing How the buttons are spaced.
  void set_button_spacing(ButtonSpacing spacing);
  /// How wide its buttons are (before go()).
  /// \param width How wide the buttons are. ButtonWidth::as_usual is a
  /// minimum here: a button whose label needs more keeps its own width.
  void set_button_width(ButtonWidth width);
  /// \a key presses button \a button_index, e.g. keys::escape for "Cancel".
  /// \param button_index The button's index, from 0; nothing happens for an
  /// index without a button.
  /// \param key The key's byte; 0 for none.
  void set_shortcut(std::int32_t button_index, char key);
  /// The key of a button, 0 if none.
  /// \param button_index The button's index, from 0.
  /// \return The key's byte; 0 if the button has none or there is no button
  /// \a button_index.
  [[nodiscard]] char shortcut(std::int32_t button_index) const;

  /// Shows \a alert (in front of the window whose thread calls) and returns at
  /// once; when a button is pressed, \a invoker's message goes out with its
  /// index in "which". invalid_argument without buttons. An alert that ends
  /// without a button pressed, quit through its messenger or with the
  /// application, reports nothing, as in Haiku: a report always names a button
  /// the user pressed.
  /// \param alert The alert to show; it runs on its own thread from now on.
  /// \param invoker Sends its message, with the button's index in "which", when
  /// a button is pressed; nullptr for none.
  /// \return The messenger of the alert's looper; ErrorCode::invalid_argument
  /// if \a alert is nullptr or has no buttons, or the error of starting its
  /// looper.
  [[nodiscard]] static std::expected<Messenger, Error> go(
      std::unique_ptr<Alert> alert, std::unique_ptr<Invoker> invoker = nullptr);
  /// The same with a callback; \a done runs on the alert's thread, so send a
  /// message to reach a window.
  /// \param alert The alert to show; it runs on its own thread from now on.
  /// \param done Called once with the pressed button's index, from 0; not
  /// called if the alert ends without a button pressed.
  /// \return The messenger of the alert's looper; ErrorCode::invalid_argument
  /// if \a alert is nullptr or has no buttons, or the error of starting its
  /// looper.
  [[nodiscard]] static std::expected<Messenger, Error> go(
      std::unique_ptr<Alert> alert,
      std::function<void(std::int32_t which)> done);

  /// A button pressed: reports it and quits.
  /// \param message The message to handle; owned by the looper, not nullptr.
  /// Other messages go to Window::message_received().
  void message_received(Message* message) override;

  /// Adds a button, which becomes the default button.
  /// \param label The button's label; an empty label adds no button.
  /// \param key The key that presses it; 0 for none.
  void add_button(std::string_view label, char key = 0);
  /// The number of buttons.
  /// \return The number of buttons.
  [[nodiscard]] std::int32_t count_buttons() const;
  /// Button \a index, or nullptr.
  /// \param index The button's index, from 0.
  /// \return The button, owned by the alert's layout; nullptr if there is no
  /// button \a index.
  [[nodiscard]] Button* button_at(std::int32_t index);
  /// As above, for a alert that is only read (ADR-162).
  /// \param index The button's index, from 0.
  /// \return The button, owned by the alert's layout; nullptr if there is no
  /// button \a index.
  [[nodiscard]] const Button* button_at(std::int32_t index) const;
  /// The view that shows the text.
  /// \return The text view, owned by the alert.
  [[nodiscard]] TextView* text_view();
  /// As above, for a alert that is only read (ADR-162).
  /// \return The text view, owned by the alert.
  [[nodiscard]] const TextView* text_view() const;

  /// Where an alert of that size goes on the screen: centered, a quarter down.
  /// \param width The alert's width, in logical pixels.
  /// \param height The alert's height, in logical pixels.
  /// \return The alert's left top corner, in screen coordinates, on the screen
  /// of the window whose thread calls, if any.
  [[nodiscard]] static gfx::Point alert_position(float width, float height);

  /// Role alert, its text as description.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  class KeyFilter;

  void init(std::string_view text, std::string_view button1,
            std::string_view button2, std::string_view button3,
            ButtonWidth width, ButtonSpacing spacing, AlertType type);
  [[nodiscard]] static std::unique_ptr<Button> create_button(
      std::int32_t which, std::string_view label);
  void create_type_icon();
  void prepare(const gfx::Rect* parent_frame);
  [[nodiscard]] gfx::Point position_in(const gfx::Rect& frame) const;
  [[nodiscard]] static std::expected<Messenger, Error> show_alert(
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
