// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <ngui_showcase/commands.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/message.hpp>

#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using ngui::four_char_code;

// The toolkit's messages a window sees (app_defs.hpp), the internal ones of
// its window by their code, and the showcase's own commands.
constexpr auto command_names =
    std::to_array<std::pair<std::uint32_t, const char*>>({
        {ngui::msg_quit_requested, "quit requested"},
        {ngui::msg_no_reply, "no reply"},
        {ngui::msg_reply, "reply"},
        {ngui::msg_message_not_understood, "not understood"},
        {ngui::msg_set_property, "set property"},
        {ngui::msg_get_property, "get property"},
        {ngui::msg_count_properties, "count properties"},
        {ngui::msg_execute_property, "execute property"},
        {ngui::msg_get_supported_suites, "get supported suites"},
        {ngui::msg_argv_received, "arguments received"},
        {ngui::msg_ready_to_run, "ready to run"},
        {ngui::msg_pulse, "pulse"},
        {ngui::msg_about_requested, "about requested"},
        {ngui::msg_mouse_down, "mouse down"},
        {ngui::msg_mouse_up, "mouse up"},
        {ngui::msg_mouse_moved, "mouse moved"},
        {ngui::msg_mouse_idle, "mouse idle"},
        {ngui::msg_mouse_wheel_changed, "mouse wheel"},
        {ngui::msg_key_down, "key down"},
        {ngui::msg_key_up, "key up"},
        {ngui::msg_window_resized, "window resized"},
        {ngui::msg_window_moved, "window moved"},
        {ngui::msg_window_activated, "window activated"},
        {ngui::msg_minimize, "minimize"},
        {ngui::msg_screen_changed, "screen changed"},
        {ngui::msg_look_changed, "look changed"},
        {ngui::msg_colors_updated, "colors updated"},
        {ngui::msg_blending_changed, "blending changed"},
        {ngui::msg_refs_received, "files chosen"},
        {ngui::msg_save_requested, "save requested"},
        {ngui::msg_cancel, "cancel"},
        {ngui::msg_simple_data, "data"},
        {ngui::msg_mime_data, "MIME data"},
        {ngui::msg_drop_begin, "drop begins"},
        {ngui::msg_drop_position, "drop position"},
        {ngui::msg_drop_file, "file dropped"},
        {ngui::msg_drop_text, "text dropped"},
        {ngui::msg_drop_complete, "drop complete"},
        {ngui::msg_update_status_bar, "update status bar"},
        {ngui::msg_reset_status_bar, "reset status bar"},
        {ngui::msg_cut, "cut"},
        {ngui::msg_copy, "copy"},
        {ngui::msg_paste, "paste"},
        {ngui::msg_select_all, "select all"},
        {ngui::msg_undo, "undo"},
        {ngui::msg_input_method_event, "input method"},
        // internal messages of the window, by their code
        {four_char_code("_UPD"), "update (internal)"},
        {four_char_code("_DIV"), "delayed invalidate (internal)"},
        {four_char_code("_ACQ"), "activate request (internal)"},
        {four_char_code("_ACH"), "application activated (internal)"},
        {four_char_code("_DTK"), "drag tracking (internal)"},
        {four_char_code("_MTT"), "menu tracking (internal)"},
        {four_char_code("_MTH"), "menu hook (internal)"},
        {four_char_code("_MIC"), "mouse idle check (internal)"},
        {four_char_code("_TTC"), "tool tip close (internal)"},
        {four_char_code("_BMV"), "option value (internal)"},
        {four_char_code("_TVB"), "caret blink (internal)"},
        {four_char_code("_TVP"), "text tracking (internal)"},
        {four_char_code("_SBR"), "scroll bar repeat (internal)"},
        {four_char_code("rept"), "spinner repeat (internal)"},
        {four_char_code("_ARQ"), "accessibility requested (internal)"},
        {four_char_code("_ANN"), "announce (internal)"},
        {four_char_code("_ACA"), "accessible action"},
        {four_char_code("_SCC"), "system colors changed"},
        // the showcase's commands
        {msg_open_topic, "open topic"},
        {msg_plugin_loaded, "plugin loaded"},
        {msg_colors_chosen, "colors chosen"},
        {msg_toggle_sounds, "toggle sounds"},
        {msg_app_status, "application status"},
        {msg_notification_clicked, "notification clicked"},
        {msg_activate, "activate"},
        {msg_looks_registered, "looks registered"},
        {msg_mark_colors, "mark colors"},
        {msg_mark_sounds, "mark sounds"},
        {msg_switch_look, "switch look"},
        {msg_color_scheme, "color scheme"},
        {msg_dark_colors, "dark colors"},
        {msg_accent, "accent"},
        {msg_fixed_accent, "fixed accent"},
        {msg_choose_plugin, "choose plugin"},
        {msg_plugin_chosen, "plugin chosen"},
        {msg_ping, "ping"},
        {msg_pong, "pong"},
        {msg_grow_to_fit, "grow to fit"},
        {msg_quit_all, "quit all"},
    });

}  // namespace

std::int32_t current_fixed_accent() {
  if (ngui::Application::accent_color() != ngui::AccentColor::custom) {
    return -1;
  }
  const ngui::gfx::Color own = ngui::Application::custom_accent_color();
  for (std::int32_t index = 0; const FixedAccent& fixed : fixed_accents) {
    if (fixed.color == own) {
      return index;
    }
    index++;
  }
  return -1;
}

const char* topic_title(Topic topic) {
  switch (topic) {
    case Topic::overview:
      return LIBNGUI_TRANSLATE("NewGUI Showcase");
    case Topic::controls:
      return LIBNGUI_TRANSLATE("Controls");
    case Topic::text:
      return LIBNGUI_TRANSLATE("Text");
    case Topic::lists:
      return LIBNGUI_TRANSLATE("Lists and tables");
    case Topic::layout:
      return LIBNGUI_TRANSLATE("Layout");
    case Topic::looks:
      return LIBNGUI_TRANSLATE("Looks and colors");
    case Topic::messaging:
      return LIBNGUI_TRANSLATE("Messaging");
    case Topic::drawing:
      return LIBNGUI_TRANSLATE("Drawing");
    case Topic::drag_drop:
      return LIBNGUI_TRANSLATE("Drag and drop");
  }
  return "";
}

const char* topic_summary(Topic topic) {
  switch (topic) {
    case Topic::overview:
      return LIBNGUI_TRANSLATE("What NewGUI is and how this program shows it.");
    case Topic::controls:
      return LIBNGUI_TRANSLATE(
          "Buttons, check boxes, switches, radio buttons, sliders, spinners "
          "and menu fields.");
    case Topic::text:
      return LIBNGUI_TRANSLATE(
          "Text fields, a stylable text view, the clipboard and the "
          "user's formats.");
    case Topic::lists:
      return LIBNGUI_TRANSLATE(
          "A list to reorder by dragging, an outline and a sortable table.");
    case Topic::layout:
      return LIBNGUI_TRANSLATE(
          "Groups, grids, split views, cards and tabs that follow the "
          "window's size.");
    case Topic::looks:
      return LIBNGUI_TRANSLATE(
          "The looks, a look loaded as a plugin, light and dark, the "
          "accent and the palette.");
    case Topic::messaging:
      return LIBNGUI_TRANSLATE(
          "Messages between windows, replies, message runners and alerts.");
    case Topic::drawing:
      return LIBNGUI_TRANSLATE(
          "A view that draws itself: shapes, gradients, paths and icons.");
    case Topic::drag_drop:
      return LIBNGUI_TRANSLATE(
          "Drags between views and windows, and text and files to and from "
          "other applications.");
  }
  return "";
}

std::string command_name(std::uint32_t what) {
  // a loop, not std::ranges::find(): its iterator over a std::array is a
  // pointer in libstdc++ and libc++, which clang-tidy wants declared auto*
  // (readability-qualified-auto), but a class in MSVC's library
  for (const auto& [code, name] : command_names) {
    if (code == what) {
      return name;
    }
  }
  return {};
}

std::string command_code(std::uint32_t what) {
  std::string code;
  bool printable = true;
  for (int shift = 24; shift >= 0; shift -= 8) {
    const auto c = static_cast<char>((what >> shift) & 0xffU);
    printable = printable && c >= 0x20 && c < 0x7f;
    code += c;
  }
  return printable ? code : std::format("0x{:08x}", what);
}

}  // namespace ngui_showcase_app
