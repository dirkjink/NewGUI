/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The commands the showcase's windows and its application send each other,
// the topics it has a window for, and the readable names of the messages its
// monitors show.

#include <libngui/message.hpp>

#include <array>
#include <cstdint>
#include <string>

namespace ngui_showcase_app {

/// The topics of the showcase, one window each.
enum class Topic : std::uint8_t {
  overview,   ///< What NewGUI is; opens the other windows.
  controls,   ///< Buttons, check boxes, sliders, spinners, menu fields.
  text,       ///< Text fields, a stylable text view, the clipboard.
  lists,      ///< List views, outline lists and a column list view.
  layout,     ///< Groups, grids, split views, cards and tabs.
  looks,      ///< Looks, plugins, light and dark, the palette.
  messaging,  ///< Messages, messengers, replies, runners and alerts.
  drawing,    ///< The canvas: shapes, gradients, paths and icons.
  drag_drop   ///< Drag and drop in the application and with the system.
};

/// Every topic, in the order of the menus.
inline constexpr std::array<Topic, 9> all_topics = {
    Topic::overview,  Topic::controls, Topic::text,
    Topic::lists,     Topic::layout,   Topic::looks,
    Topic::messaging, Topic::drawing,  Topic::drag_drop};

/// The title of \a topic's window, translated.
/// \param topic The topic.
/// \return Its title, valid for the lifetime of the program.
const char* topic_title(Topic topic);

/// One sentence on what \a topic's window shows, translated.
/// \param topic The topic.
/// \return The sentence, valid for the lifetime of the program.
const char* topic_summary(Topic topic);

// To the application

/// Opens the window of the topic in the int32 "topic", or brings it to the
/// front.
inline constexpr std::uint32_t msg_open_topic = ngui::four_char_code("TOPC");
/// A look plugin was registered: the application tells every window
/// (msg_looks_registered).
inline constexpr std::uint32_t msg_plugin_loaded = ngui::four_char_code("PLGL");
/// A synchronous question to the application; its reply carries the int32
/// "windows" and the string "looks".
inline constexpr std::uint32_t msg_app_status = ngui::four_char_code("STAT");

/// A notification of the window "Messaging" was clicked: the application
/// passes it on to that window.
inline constexpr std::uint32_t msg_notification_clicked =
    ngui::four_char_code("NCLK");

// To every window

/// Brings the window to the front.
inline constexpr std::uint32_t msg_activate = ngui::four_char_code("ACTV");
/// The registered looks changed: the menu "Look" is made anew.
inline constexpr std::uint32_t msg_looks_registered =
    ngui::four_char_code("LKRG");
/// Makes the look in the string "id" the application's.
inline constexpr std::uint32_t msg_switch_look = ngui::four_char_code("LOOK");
/// Shows the colors of the int32 "scheme" (ngui::ColorScheme).
inline constexpr std::uint32_t msg_color_scheme = ngui::four_char_code("SCHM");
/// Opens the file panel to choose a look plugin.
inline constexpr std::uint32_t msg_choose_plugin = ngui::four_char_code("CHPL");
/// The file panel's choice of a look plugin, in the strings "paths".
inline constexpr std::uint32_t msg_plugin_chosen = ngui::four_char_code("PLCH");
/// Asks for an answer: the window replies msg_pong with its title.
inline constexpr std::uint32_t msg_ping = ngui::four_char_code("PING");
/// The answer to msg_ping, with the string "from".
inline constexpr std::uint32_t msg_pong = ngui::four_char_code("PONG");
/// Grows the window to the preferred size of its views if it is smaller,
/// after a look change has been laid out.
inline constexpr std::uint32_t msg_grow_to_fit = ngui::four_char_code("GROW");
/// Quits the showcase: the window asks the application (Command+Q).
inline constexpr std::uint32_t msg_quit_all = ngui::four_char_code("QALL");

/// The readable name of the message \a what: the toolkit's own messages and
/// the commands above; empty for others, such as the commands of a single
/// topic's window, whose four characters say enough.
/// \param what The message's command.
/// \return Its name, such as "mouse down"; empty if it has none.
std::string command_name(std::uint32_t what);

/// \a what as its four characters, such as "_MDN"; a command with a
/// character that cannot be shown is written in hexadecimal.
/// \param what The message's command.
/// \return Its code as text.
std::string command_code(std::uint32_t what);

}  // namespace ngui_showcase_app
