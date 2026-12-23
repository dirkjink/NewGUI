/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Text: text fields (one hides what is typed), a text view whose selection
// the buttons style, the menu "Edit" for the clipboard, whose commands the
// window passes on to the text view with the focus (the monitor shows both
// deliveries), and numbers and dates as the user's locale writes them.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>

#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_name = four_char_code("TNAM");
constexpr std::uint32_t msg_plain = four_char_code("TPLN");
constexpr std::uint32_t msg_bold = four_char_code("TBLD");
constexpr std::uint32_t msg_large = four_char_code("TLRG");
constexpr std::uint32_t msg_accent = four_char_code("TACC");

// The content is TextContent of text_window.ngui, the menu "Edit" its
// EditMenu, built here by hand with the same names; the unnamed views have
// empty names (ADR-146, S4).
class TextWindow : public ShowcaseWindow {
 public:
  explicit TextWindow(gfx::Rect frame) : ShowcaseWindow(Topic::text, frame) {
    // the clipboard's commands, for the text view with the focus
    auto edit = std::make_unique<widgets::Menu>(LIBNGUI_TRANSLATE("Edit"));
    layout::builder::Menu<>(edit.get())
        .add_item(LIBNGUI_TRANSLATE("Undo"), msg_undo, 'Z')
        .add_separator()
        .add_item(LIBNGUI_TRANSLATE("Cut"), msg_cut, 'X')
        .add_item(LIBNGUI_TRANSLATE("Copy"), msg_copy, 'C')
        .add_item(LIBNGUI_TRANSLATE("Paste"), msg_paste, 'V')
        .add_separator()
        .add_item(LIBNGUI_TRANSLATE("Select all"), msg_select_all, 'A');
    add_menu(std::move(edit), "edit_menu");

    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get())
        .add(make_fields())
        .add(make_notes(), 1.0F)
        .add(make_formats());
    set_content(
        LIBNGUI_TRANSLATE(
            "Typing reaches the window as key messages, which it passes to\n"
            "the view with the focus. The menu \"Edit\" sends its commands to\n"
            "the window, which posts them on to that view: the monitor shows\n"
            "the message twice, to the window and then to the text view."),
        std::move(content));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_name: {
        const std::string name(name_->text());
        set_status(name.empty() ? LIBNGUI_TRANSLATE("No name given.")
                                : LIBNGUI_TRANSLATE("Hello, ") + name);
        return;
      }
      case msg_plain:
      case msg_bold:
      case msg_large:
      case msg_accent:
        style(message->what);
        return;
      case msg_undo:
      case msg_cut:
      case msg_copy:
      case msg_paste:
      case msg_select_all:
        // to the text view with the focus, through the queue
        if (auto* focus = dynamic_cast<widgets::TextView*>(current_focus())) {
          (void)post_message(*message, focus);
        } else {
          set_status(LIBNGUI_TRANSLATE("No text has the focus."));
        }
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

 private:
  // A name field that greets on Enter, and a password field.
  std::unique_ptr<View> make_fields() {
    auto name = std::make_unique<widgets::TextField>(
        "name", LIBNGUI_TRANSLATE("Name:"), "",
        std::make_unique<Message>(msg_name));
    name->set_tool_tip(
        LIBNGUI_TRANSLATE("Enter or leaving the field sends it"));
    name_ = name.get();
    auto password = std::make_unique<widgets::TextField>(
        "password", LIBNGUI_TRANSLATE("Password:"), "", nullptr);
    // bullets instead of the text, which cannot be copied
    password->text_view()->hide_typing(true);
    auto fields =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(fields.get())
        .add(std::move(name))
        .add(std::move(password));
    return fields;
  }

  // A stylable text view, scrolled, with buttons that style its selection.
  std::unique_ptr<View> make_notes() {
    auto notes = std::make_unique<widgets::TextView>("notes");
    notes->set_stylable(true);
    notes->set_accessible_name(LIBNGUI_TRANSLATE("Notes"));
    notes->set_text(
        "Select some text and style it with the buttons below; the menu "
        "\"Edit\" cuts, copies and pastes it.\n"
        "The bundled fonts, and the system's for what they lack: "
        "\u00e4\u00f6\u00fc \u00df \u2192 \u65e5\u672c\u8a9e "
        "\u0395\u03bb\u03bb\u03b7\u03bd\u03b9\u03ba\u03ac\n"
        "Right to left: \u05e9\u05dc\u05d5\u05dd "
        "\u0645\u0631\u062d\u0628\u0627\n");
    notes_ = notes.get();
    auto scroll = std::make_unique<widgets::ScrollView>(
        "", std::move(notes), ViewFlags{}, false, true);
    scroll->set_explicit_min_size({layout::size_unset, 90});

    auto buttons =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(buttons.get())
        .add(std::make_unique<widgets::Button>(
            "plain_button", LIBNGUI_TRANSLATE("Plain"),
            std::make_unique<Message>(msg_plain)))
        .add(std::make_unique<widgets::Button>(
            "bold_button", LIBNGUI_TRANSLATE("Bold"),
            std::make_unique<Message>(msg_bold)))
        .add(std::make_unique<widgets::Button>(
            "large_button", LIBNGUI_TRANSLATE("Large"),
            std::make_unique<Message>(msg_large)))
        .add(std::make_unique<widgets::Button>(
            "accent_button", LIBNGUI_TRANSLATE("Accent"),
            std::make_unique<Message>(msg_accent)))
        .add_glue();
    auto page =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(page.get())
        .add(std::move(scroll), 1.0F)
        .add(std::move(buttons));
    return page;
  }

  // A number, today's date and the time as the user's locale writes them.
  static std::unique_ptr<View> make_formats() {
    const std::time_t now = std::time(nullptr);
    const std::string text =
        LIBNGUI_TRANSLATE("A number: ") +
        locale::NumberFormat().format(1234567.891, 2) + "\n" +
        LIBNGUI_TRANSLATE("Today: ") +
        locale::DateFormat().format(now, locale::DateFormatStyle::long_form) +
        ", " +
        locale::TimeFormat().format(now, locale::TimeFormatStyle::short_form);
    auto formats = std::make_unique<widgets::Label>("formats", text);
    auto inner =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(inner.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(formats));
    auto box = std::make_unique<widgets::GroupBox>("formats_box");
    box->set_label(LIBNGUI_TRANSLATE("In the user's formats"));
    box->add_child(std::move(inner));
    return box;
  }

  // Styles the selection of the notes (or what is typed next).
  void style(std::uint32_t what) {
    switch (what) {
      case msg_plain: {
        const text::Font plain = text::Font::plain();
        const gfx::Color color =
            look::Palette::current().get(look::ColorRole::document_text);
        notes_->set_font_and_color(&plain, text::font_all, &color);
        set_status(LIBNGUI_TRANSLATE("Plain text."));
        break;
      }
      case msg_bold: {
        const text::Font bold = text::Font::bold();
        notes_->set_font_and_color(&bold, text::FontMode::family_and_style);
        set_status(LIBNGUI_TRANSLATE("Bold text."));
        break;
      }
      case msg_large: {
        text::Font large;
        large.set_size(20);
        notes_->set_font_and_color(&large, text::FontMode::size);
        set_status(LIBNGUI_TRANSLATE("Large text."));
        break;
      }
      default: {
        // the accent of the application's colors, light or dark
        const gfx::Color accent =
            look::Palette::current().get(look::ColorRole::status_bar);
        notes_->set_font_and_color(nullptr, text::FontModeFlags{}, &accent);
        set_status(LIBNGUI_TRANSLATE("Text in the accent color."));
        break;
      }
    }
  }

  widgets::TextField* name_ = nullptr;
  widgets::TextView* notes_ = nullptr;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_text_window(gfx::Rect frame) {
  return std::make_unique<TextWindow>(frame);
}

}  // namespace ngui_showcase_app
