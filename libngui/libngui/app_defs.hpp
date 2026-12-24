/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Message codes of the application kit, such as msg_quit_requested, and
/// the modifier keys and mouse buttons of their events (modifiers_of(),
/// mouse_buttons_of()).

#include <libngui/error.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <expected>
#include <string_view>

namespace ngui {

// The system commands of Message::what (Haiku's AppDefs.h), with the codes
// of Haiku. Constants with the prefix msg_ (ADR-134) rather than an enum
// class, since `what` also holds the commands of applications.

/// Asks a looper to quit; it does if quit_requested() agrees
/// (B_QUIT_REQUESTED). The user's request to close a window is this message
/// with the bool user_close_field.
inline constexpr std::uint32_t msg_quit_requested = four_char_code("_QRQ");

/// NewGUI: the bool field that makes a msg_quit_requested the user's request
/// to close a window. Two senders set it to true, and no other does: a
/// platform for the close event of the window system (the close button of its
/// frame, its window menu, its shortcut), and Window for the close button of
/// the frame NewGUI draws. A window with WindowFlag::not_closable ignores a
/// request that has it; a msg_quit_requested without it is the program's own
/// (a control, a menu item, a shortcut, Looper::post_message()) and counts
/// whatever else it carries, "when" included.
inline constexpr std::string_view user_close_field = "be:user_close";

/// The answer a waiting sender gets when its message is destroyed without a
/// reply (B_NO_REPLY).
inline constexpr std::uint32_t msg_no_reply = four_char_code("_NRP");

/// A plain reply, e.g. to msg_quit_requested with the bool "result" (B_REPLY).
inline constexpr std::uint32_t msg_reply = four_char_code("RPLY");

/// The reply to a message the target did not understand, e.g. a scripting
/// message for a property it has not (B_MESSAGE_NOT_UNDERSTOOD); the int32
/// "error" and the string "message" say why.
inline constexpr std::uint32_t msg_message_not_understood =
    four_char_code("MNOT");

/// Scripting (specification 20.7): sets the property the specifiers name to the
/// "data" field (B_SET_PROPERTY).
inline constexpr std::uint32_t msg_set_property = four_char_code("PSET");

/// Scripting: asks for the property the specifiers name; the reply has it in
/// "result" (B_GET_PROPERTY).
inline constexpr std::uint32_t msg_get_property = four_char_code("PGET");

/// Scripting: creates an item of the property, e.g. a list item
/// (B_CREATE_PROPERTY).
inline constexpr std::uint32_t msg_create_property = four_char_code("PCRT");

/// Scripting: deletes the item the specifiers name (B_DELETE_PROPERTY).
inline constexpr std::uint32_t msg_delete_property = four_char_code("PDEL");

/// Scripting: asks how many items the property has; the reply has the int32
/// "result" (B_COUNT_PROPERTIES).
inline constexpr std::uint32_t msg_count_properties = four_char_code("PCNT");

/// Scripting: does what the property stands for, e.g. clicks a button
/// (B_EXECUTE_PROPERTY).
inline constexpr std::uint32_t msg_execute_property = four_char_code("PEXE");

/// Scripting: asks a handler which suites and properties it understands; the
/// reply has the strings "suites" and the messages "messages"
/// (B_GET_SUPPORTED_SUITES).
inline constexpr std::uint32_t msg_get_supported_suites =
    four_char_code("SUIT");

/// The command line, as strings "argv" and the int32 "argc"; to
/// Application::argv_received() (B_ARGV_RECEIVED).
inline constexpr std::uint32_t msg_argv_received = four_char_code("_ARG");

/// The application is about to process messages; to Application::ready_to_run()
/// (B_READY_TO_RUN).
inline constexpr std::uint32_t msg_ready_to_run = four_char_code("_RTR");

/// The regular pulse of the application; to Application::pulse() (B_PULSE).
inline constexpr std::uint32_t msg_pulse = four_char_code("_PUL");

/// The user asks for the about box; to Application::about_requested()
/// (B_ABOUT_REQUESTED).
inline constexpr std::uint32_t msg_about_requested = four_char_code("_ABR");

// The events of the platform, sent to the target of a
// PlatformWindow. Every one has the int64 "when", the time of the Clock in
// microseconds. Positions are logical pixels in the content area. The close
// event of the window system is msg_quit_requested with user_close_field.

/// A mouse button went down (B_MOUSE_DOWN): "where" (Point), "buttons" (int32,
/// the buttons now down, as MouseButton's bits), "clicks" (int32, 2 for a
/// double click), "modifiers" (int32).
inline constexpr std::uint32_t msg_mouse_down = four_char_code("_MDN");

/// A mouse button went up (B_MOUSE_UP): "where", "buttons", "modifiers".
inline constexpr std::uint32_t msg_mouse_up = four_char_code("_MUP");

/// The mouse moved (B_MOUSE_MOVED): "where", "buttons", "modifiers", and the
/// bool "be:exited" when it left the window. A window that cannot keep up does
/// not get every move: one that waited longer than 20 ms is dropped if the next
/// message is a newer one, except for the one that leaves the window.
inline constexpr std::uint32_t msg_mouse_moved = four_char_code("_MMV");

/// The mouse rested (B_MOUSE_IDLE): no movement for the tooltip show delay
/// (ToolTipManager::show_delay()) since it last moved. Window sends it to the
/// view under the mouse, with "where" in the view's coordinates; the view shows
/// its tooltip. Once per rest, as Haiku's app_server.
inline constexpr std::uint32_t msg_mouse_idle = four_char_code("_MSI");

/// The wheel turned (B_MOUSE_WHEEL_CHANGED): the floats "be:wheel_delta_x" and
/// "be:wheel_delta_y", positive to the right and downwards.
inline constexpr std::uint32_t msg_mouse_wheel_changed = four_char_code("_MWC");

/// A key went down (B_KEY_DOWN): "key" (int32, the key code), "bytes" (string,
/// the UTF-8 text it types, may be empty), "modifiers" (int32), "be:key_repeat"
/// (int32, how often it repeated). The key code is the key's USB HID usage ID
/// (keys::menu_key_code ...), 0 if unknown; the modifier bits are Modifier's.
inline constexpr std::uint32_t msg_key_down = four_char_code("_KYD");

/// A key went up (B_KEY_UP): "key", "bytes", "modifiers".
inline constexpr std::uint32_t msg_key_up = four_char_code("_KYU");

/// NewGUI: the modifier keys of a mouse or key event (msg_mouse_down ...,
/// msg_key_down ...), read from its int32 "modifiers".
/// \param event The event.
/// \return The keys held down; the empty set if \a event has no "modifiers".
[[nodiscard]] inline ModifierFlags modifiers_of(const Message& event) {
  return ModifierFlags::from_raw(
      static_cast<std::uint32_t>(event.get_int32("modifiers", 0)));
}

/// NewGUI: adds the int32 "modifiers" of a mouse or key event to \a event, as
/// modifiers_of() reads it.
/// \param event The event to add to.
/// \param modifiers The modifier keys held down.
/// \return As Message::add_int32().
[[nodiscard]] inline std::expected<void, Error> add_modifiers(
    Message& event, ModifierFlags modifiers) {
  return event.add_int32("modifiers",
                         static_cast<std::int32_t>(modifiers.raw()));
}

/// NewGUI: the mouse buttons of a mouse event (msg_mouse_down, msg_mouse_up,
/// msg_mouse_moved), read from its int32 "buttons".
/// \param event The event.
/// \param absent The buttons to take if \a event has no "buttons".
/// \return The buttons held down; \a absent if \a event has no "buttons".
[[nodiscard]] inline MouseButtons mouse_buttons_of(const Message& event,
                                                   MouseButtons absent = {}) {
  return MouseButtons::from_raw(static_cast<std::uint32_t>(
      event.get_int32("buttons", static_cast<std::int32_t>(absent.raw()))));
}

/// NewGUI: adds the int32 "buttons" of a mouse event to \a event, as
/// mouse_buttons_of() reads it.
/// \param event The event to add to.
/// \param buttons The mouse buttons held down.
/// \return As Message::add_int32().
[[nodiscard]] inline std::expected<void, Error> add_mouse_buttons(
    Message& event, MouseButtons buttons) {
  return event.add_int32("buttons", static_cast<std::int32_t>(buttons.raw()));
}

/// The content area changed its size or its scale (B_WINDOW_RESIZED): the
/// floats "width" and "height", logical pixels, and the float "be:scale"
/// (device pixels per logical pixel). A platform sends it for a change of the
/// scale alone too (platform::extension::PlatformWindow::scale()).
inline constexpr std::uint32_t msg_window_resized = four_char_code("_WRS");

/// The window moved (B_WINDOW_MOVED): "where", the content area's left top
/// corner on the desktop.
inline constexpr std::uint32_t msg_window_moved = four_char_code("_WMV");

/// The window became active or inactive (B_WINDOW_ACTIVATED): the bool
/// "active".
inline constexpr std::uint32_t msg_window_activated = four_char_code("_ACT");

/// The window was minimized or brought back (B_MINIMIZE): the bool "minimize";
/// from the window system, to Window::minimize().
inline constexpr std::uint32_t msg_minimize = four_char_code("_WMN");

/// NewGUI: the bool field that makes a msg_minimize a report of the window
/// system: the window is minimized or back already. A platform sets it to true;
/// Window follows without asking the window system for that state again, which
/// would report it once more. A msg_minimize without it, such as a program's
/// own, asks.
inline constexpr std::string_view reported_field = "be:reported";

/// The screen of a window changed (B_SCREEN_CHANGED): the window moved to
/// another one, or its size or scale changed. The rect "frame" (the screen on
/// the desktop, logical pixels) and the float "scale"; from the window system,
/// to Window::screen_changed().
inline constexpr std::uint32_t msg_screen_changed = four_char_code("_SCH");

/// The application became active or inactive (B_APP_ACTIVATED, the same code as
/// msg_window_activated): the bool "active". The window system sends it to the
/// application when the input focus enters its windows or leaves them all, not
/// when it moves between them.
inline constexpr std::uint32_t msg_app_activated = msg_window_activated;

/// The current look changed (LOOK_CHANGED, specification 18.5): sent by
/// LookRegistry::set_current() to every window; a window without a look of its
/// own lays out and draws anew with the new look (L11). Its views hear it in
/// message_received(), then the window itself (NewGUI: the window did not
/// before).
inline constexpr std::uint32_t msg_look_changed = four_char_code("_LKC");

/// The application's colors changed (B_COLORS_UPDATED): sent by
/// Palette::set_current() to every window, which passes it to its views
/// (BView::MessageReceived()), then to its own message_received(), as Haiku's
/// BWindow does (NewGUI: not to the window before), and draws anew.
inline constexpr std::uint32_t msg_colors_updated = four_char_code("_CLU");

/// NewGUI: the way of blending changed (Application::set_blending()): sent to
/// every window, which draws everything anew (specification 24.1).
inline constexpr std::uint32_t msg_blending_changed = four_char_code("_BLC");

/// NewGUI: the key that acts as Command changed
/// (Application::set_command_key()): sent to every window, which measures and
/// draws its views anew, as menus show the key's symbol.
inline constexpr std::uint32_t msg_command_key_changed = four_char_code("_CKC");

/// Files chosen to open (B_REFS_RECEIVED), e.g. in a FilePanel: their paths as
/// UTF-8 strings in "paths" (NewGUI; Haiku: entry_refs in "refs").
inline constexpr std::uint32_t msg_refs_received = four_char_code("_RRC");

/// A file chosen to save to (B_SAVE_REQUESTED), from a FilePanel: the folder in
/// "directory" and the file name in "name" (strings).
inline constexpr std::uint32_t msg_save_requested = four_char_code("SAVE");

/// A panel closed (B_CANCEL): from a FilePanel, with "old_what" (int32) and
/// "source" (pointer to the panel).
inline constexpr std::uint32_t msg_cancel = four_char_code("_CNC");

/// Data dropped on a view (B_SIMPLE_DATA): files from another application,
/// their paths as UTF-8 strings in "paths" (NewGUI; Haiku: entry_refs in
/// "refs"). Message::was_dropped() and drop_point() tell where.
inline constexpr std::uint32_t msg_simple_data = four_char_code("DATA");

/// Data by MIME type (B_MIME_DATA): text dropped on a view comes as
/// "text/plain" (TypeCode::mime) with the UTF-8 text.
inline constexpr std::uint32_t msg_mime_data = four_char_code("MIME");

/// A drag from another application entered the window (platform event).
inline constexpr std::uint32_t msg_drop_begin = four_char_code("_DRB");

/// The drag is at "where" in the window (platform event).
inline constexpr std::uint32_t msg_drop_position = four_char_code("_DRP");

/// A file of the drop: "path" (UTF-8) and "where" (platform event).
inline constexpr std::uint32_t msg_drop_file = four_char_code("_DRF");

/// Text of the drop: "text" (UTF-8) and "where" (platform event).
inline constexpr std::uint32_t msg_drop_text = four_char_code("_DRT");

/// The drop is complete, or the drag left: "where" if it was dropped (platform
/// event).
inline constexpr std::uint32_t msg_drop_complete = four_char_code("_DRC");

/// B_UPDATE_STATUS_BAR: StatusBar::update() with "delta" (float), "text" and
/// "trailing_text" (strings).
inline constexpr std::uint32_t msg_update_status_bar = four_char_code("_UPS");

/// B_RESET_STATUS_BAR: StatusBar::reset() with "label" and "trailing_label"
/// (strings).
inline constexpr std::uint32_t msg_reset_status_bar = four_char_code("_RES");

/// B_CUT: cut the selection to the clipboard (Command+X goes to the focus
/// view).
inline constexpr std::uint32_t msg_cut = four_char_code("CCUT");

/// B_COPY: copy the selection (Command+C).
inline constexpr std::uint32_t msg_copy = four_char_code("COPY");

/// B_PASTE: paste the clipboard (Command+V).
inline constexpr std::uint32_t msg_paste = four_char_code("PSTE");

/// B_SELECT_ALL: select everything (Command+A).
inline constexpr std::uint32_t msg_select_all = four_char_code("SALL");

/// B_UNDO: undo (or redo) the last change, e.g. of a text view.
inline constexpr std::uint32_t msg_undo = four_char_code("UNDO");

/// B_INPUT_METHOD_EVENT: an input method composes text; to the focus view.
/// "be:opcode" (int32) is one of input_method_started ...; with
/// input_method_changed "be:string" (the text composed so far), "be:confirmed"
/// (bool, whether it is final), "be:selection" (two int32, byte offsets of the
/// part the input method works on) and optionally pairs of "be:clause_start"
/// and "be:clause_end".
inline constexpr std::uint32_t msg_input_method_event = four_char_code("IMEV");

/// B_INPUT_METHOD_STARTED: composition begins.
inline constexpr std::int32_t input_method_started = 0;
/// B_INPUT_METHOD_STOPPED: composition ends; the final text, if any, came
/// confirmed or as key events.
inline constexpr std::int32_t input_method_stopped = 1;
/// B_INPUT_METHOD_CHANGED: the composed text changed.
inline constexpr std::int32_t input_method_changed = 2;
/// B_INPUT_METHOD_LOCATION_REQUEST: the input method asks where the text is.
inline constexpr std::int32_t input_method_location_request = 3;

}  // namespace ngui
