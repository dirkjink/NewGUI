/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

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

/*! What an alert is about (Haiku's alert_type). */
enum class AlertType : std::uint8_t {
  empty,   /*!< B_EMPTY_ALERT */
  info,    /*!< B_INFO_ALERT */
  idea,    /*!< B_IDEA_ALERT */
  warning, /*!< B_WARNING_ALERT */
  stop     /*!< B_STOP_ALERT */
};

/*! How the buttons of an alert are spaced (Haiku's button_spacing). */
enum class ButtonSpacing : std::uint8_t {
  even,  /*!< B_EVEN_SPACING */
  offset /*!< B_OFFSET_SPACING: the first button apart from the others. */
};

/*! A modal window with a text and up to three buttons (Haiku's BAlert,
    module W6): the buttons sit at the bottom right, the last one is the
    default button; a key given to a button presses it. go() shows it; it
    closes when a button is pressed, which it reports with the button's
    index ("which", 0 for the first).

    Differences to Haiku: Go() is asynchronous only, as NewGUI's
    PopUpMenu::go(): it shows the alert and returns at once, the result
    arrives through the invoker's message or a callback (Haiku's blocking
    go() returned the index). It is static, as the alert is handed to its
    thread. The type icons are NewGUI's own SVG icons, drawn by the
    VectorIconRenderer (none without one) and anew for the window's scale.
    No sound, no archiving and scripting. The alert is modal to the
    application (BWindowFeel::ModalApp).
*/
class NGUI_EXPORT Alert : public BWindow {
 public:
  Alert();
  /*!< An empty info alert, buttons as wide as the widest. */
  Alert(std::string_view title, std::string_view text, std::string_view button1,
        std::string_view button2 = {}, std::string_view button3 = {},
        BButtonWidth width = BButtonWidth::AsUsual,
        AlertType type = AlertType::info);
  /*!< An alert with \a text and the buttons that have a
       label. */
  Alert(std::string_view title, std::string_view text, std::string_view button1,
        std::string_view button2, std::string_view button3, BButtonWidth width,
        ButtonSpacing spacing, AlertType type = AlertType::info);
  /*!< The same with the buttons' \a spacing. */
  ~Alert() override;
  /*!< Destroys it. */

  AlertType Type() const;
  /*!< What it is about. */
  void SetType(AlertType type);
  /*!< What it is about; its icon, unless set_icon() gave
       one. */
  void set_icon(std::unique_ptr<gfx::Bitmap> bitmap);
  /*!< The icon left of the text instead of the type's
       (Haiku took ownership of the pointer); nullptr
       brings the type's back. */
  gfx::Bitmap* icon() const;
  /*!< The icon, once shown: set_icon()'s or the type's;
       nullptr if none (no type icon without a
       VectorIconRenderer). */
  void set_text(std::string_view text);
  /*!< Its text. */
  void set_button_spacing(ButtonSpacing spacing);
  /*!< How its buttons are spaced (before go()). */
  void set_button_width(BButtonWidth width);
  /*!< How wide its buttons are (before go()). */
  void set_shortcut(std::int32_t button_index, char key);
  /*!< \a key presses button \a button_index, e.g.
       keys::kEscape for "Cancel". */
  char shortcut(std::int32_t button_index) const;
  /*!< The key of a button, 0 if none. */

  static std::expected<BMessenger, Error> go(
      std::unique_ptr<Alert> alert,
      std::unique_ptr<BInvoker> invoker = nullptr);
  /*!< Shows \a alert (in front of the window whose thread
       calls) and returns at once; when a button is
       pressed, \a invoker's message goes out with its
       index in "which". InvalidArgument without buttons. */
  static std::expected<BMessenger, Error> go(
      std::unique_ptr<Alert> alert,
      std::function<void(std::int32_t which)> done);
  /*!< The same with a callback; \a done runs on the
       alert's thread, so send a message to reach a
       window. */

  void MessageReceived(BMessage* message) override;
  /*!< A button pressed: reports it and quits. */

  void add_button(std::string_view label, char key = 0);
  /*!< Adds a button, which becomes the default button. */
  std::int32_t count_buttons() const;
  /*!< The number of buttons. */
  Button* button_at(std::int32_t index) const;
  /*!< Button \a index, or nullptr. */
  TextView* text_view() const;
  /*!< The view that shows the text. */

  static gfx::Point alert_position(float width, float height);
  /*!< Where an alert of that size goes on the screen:
       centered, a quarter down. */

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role alert, its text as description. */

 private:
  class KeyFilter;

  void init(std::string_view text, std::string_view button1,
            std::string_view button2, std::string_view button3,
            BButtonWidth width, ButtonSpacing spacing, AlertType type);
  Button* create_button(std::int32_t which, std::string_view label);
  void create_type_icon();
  void prepare(const gfx::Rect* parent_frame);
  gfx::Point position_in(const gfx::Rect& frame) const;
  static std::expected<BMessenger, Error> show_alert(
      std::unique_ptr<Alert> alert);

  BView* icon_view_ = nullptr;
  TextView* text_view_ = nullptr;
  layout::GroupLayout* button_layout_ = nullptr;
  std::vector<Button*> buttons_;
  std::vector<char> keys_;
  AlertType type_ = AlertType::info;
  ButtonSpacing button_spacing_ = ButtonSpacing::even;
  BButtonWidth button_width_ = BButtonWidth::AsUsual;
  std::unique_ptr<BInvoker> invoker_;
  std::function<void(std::int32_t)> done_;
  bool reported_ = false;
};

}  // namespace ngui::widgets
