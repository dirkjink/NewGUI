// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/private/sdl_events.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/application_link.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/interface_scale.hpp>
#include <libngui/private/foundation/utf8_text.hpp>

#include <SDL3/SDL_mouse.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::platform::details {

namespace {

// The byte of a key that types no text, as Haiku's B_ENTER ...; empty for
// the others. By scancode, since these keys do not depend on the layout.
std::string_view control_bytes(SDL_Scancode scancode) {
  static constexpr auto bytes = std::to_array<char>(
      {keys::enter, keys::tab, keys::backspace, keys::escape, keys::left_arrow,
       keys::right_arrow, keys::up_arrow, keys::down_arrow, keys::insert,
       keys::del, keys::home, keys::end, keys::page_up, keys::page_down,
       keys::function_key});
  const auto byte = [](std::size_t index) {
    return std::string_view(&bytes.at(index), 1);
  };
  switch (scancode) {
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
      return byte(0);
    case SDL_SCANCODE_TAB:
      return byte(1);
    case SDL_SCANCODE_BACKSPACE:
      return byte(2);
    case SDL_SCANCODE_ESCAPE:
      return byte(3);
    case SDL_SCANCODE_LEFT:
      return byte(4);
    case SDL_SCANCODE_RIGHT:
      return byte(5);
    case SDL_SCANCODE_UP:
      return byte(6);
    case SDL_SCANCODE_DOWN:
      return byte(7);
    case SDL_SCANCODE_INSERT:
      return byte(8);
    case SDL_SCANCODE_DELETE:
      return byte(9);
    case SDL_SCANCODE_HOME:
      return byte(10);
    case SDL_SCANCODE_END:
      return byte(11);
    case SDL_SCANCODE_PAGEUP:
      return byte(12);
    case SDL_SCANCODE_PAGEDOWN:
      return byte(13);
    default:
      if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12) {
        return byte(14);
      }
      return {};
  }
}

Message stamped(std::uint32_t what, Clock::Time when) {
  Message message(what);
  (void)message.add_int64("when", when.count());
  return message;
}

Message stamped(std::uint32_t what, const TranslationContext& context) {
  return stamped(what, context.when);
}

Message mouse_message(std::uint32_t what, gfx::Point where,
                      MouseButtons buttons, const TranslationContext& context) {
  Message message = stamped(what, context);
  (void)message.add_point("where", where);
  (void)add_mouse_buttons(message, buttons);
  (void)add_modifiers(message, context.modifiers);
  return message;
}

// SDL's position \a where in the window \a id, in logical pixels.
gfx::Point logical_position(const TranslationContext& context, SDL_WindowID id,
                            gfx::Point where) {
  const float scale = context.interface_scale
                          ? usable_factor(context.interface_scale(id))
                          : 1.0F;
  return {where.x / scale, where.y / scale};
}

MouseButtons button_bit(std::uint8_t button) {
  switch (button) {
    case SDL_BUTTON_LEFT:
      return MouseButton::primary;
    case SDL_BUTTON_RIGHT:
      return MouseButton::secondary;
    case SDL_BUTTON_MIDDLE:
      return MouseButton::tertiary;
    default:
      return {};
  }
}

// The byte offset of a character (internal).
std::int32_t byte_offset(std::string_view text, std::int32_t characters) {
  // the byte offset of the character \a characters of UTF-8 \a text (its
  // end if there are fewer)
  std::int32_t count = 0;
  for (std::size_t i = 0; i < text.size(); i++) {
    if (ngui::details::is_utf8_continuation(text[i])) {
      continue;
    }
    if (count == characters) {
      return static_cast<std::int32_t>(i);
    }
    count++;
  }
  return static_cast<std::int32_t>(text.size());
}

}  // namespace

ModifierFlags modifiers_of(SDL_Keymod modifiers) {
#if LIBNGUI_IS(OS_MACOS)
  // Mac keyboards: Cmd (SDL's GUI) is Command and Option (SDL's Alt) is
  // Option, as in Haiku's keymaps for them; Ctrl is Control.
  const auto command = static_cast<SDL_Keymod>(SDL_KMOD_GUI);
  const auto control = static_cast<SDL_Keymod>(SDL_KMOD_CTRL);
  const auto option = static_cast<SDL_Keymod>(SDL_KMOD_ALT);
#else
  // PC keyboards: Alt is Command and Ctrl Control, as in Haiku's default
  // keymap; with CommandKey::control the two swap, as usual under Windows
  // and Linux (Application::set_command_key()). The Windows or Super key is
  // Option.
  const bool ctrl_is_command = details::command_key() == CommandKey::control;
  const auto command =
      static_cast<SDL_Keymod>(ctrl_is_command ? SDL_KMOD_CTRL : SDL_KMOD_ALT);
  const auto control =
      static_cast<SDL_Keymod>(ctrl_is_command ? SDL_KMOD_ALT : SDL_KMOD_CTRL);
  const auto option = static_cast<SDL_Keymod>(SDL_KMOD_GUI);
#endif
  ModifierFlags flags;
  if ((modifiers & SDL_KMOD_SHIFT) != 0) {
    flags.set(Modifier::shift);
  }
  if ((modifiers & command) != 0) {
    flags.set(Modifier::command);
  }
  if ((modifiers & control) != 0) {
    flags.set(Modifier::control);
  }
  if ((modifiers & option) != 0) {
    flags.set(Modifier::option);
  }
  if ((modifiers & SDL_KMOD_CAPS) != 0) {
    flags.set(Modifier::caps_lock);
  }
  if ((modifiers & SDL_KMOD_NUM) != 0) {
    flags.set(Modifier::num_lock);
  }
  if ((modifiers & SDL_KMOD_SCROLL) != 0) {
    flags.set(Modifier::scroll_lock);
  }
  return flags;
}

MouseButtons buttons_of(SDL_MouseButtonFlags buttons) {
  MouseButtons down;
  down.set(MouseButton::primary, (buttons & SDL_BUTTON_LMASK) != 0);
  down.set(MouseButton::secondary, (buttons & SDL_BUTTON_RMASK) != 0);
  down.set(MouseButton::tertiary, (buttons & SDL_BUTTON_MMASK) != 0);
  return down;
}

Message drop_message(std::uint32_t what, gfx::Point where, Clock::Time when) {
  Message message = stamped(what, when);
  (void)message.add_point("where", where);
  return message;
}

Message drop_data_message(std::span<const extension::DragItem> items,
                          gfx::Point where, Clock::Time when) {
  Message message = drop_message(extension::drop_data, where, when);
  for (const extension::DragItem& item : items) {
    (void)message.add_data(item.type, TypeCode::mime, item.data);
  }
  return message;
}

namespace {

// Appends the messages of a drop with all its data: drop_data, then
// msg_drop_complete.
void append_drop_payload(const SDL_Event& event,
                         const TranslationContext& context,
                         std::vector<TranslatedEvent>& translated) {
  if (const auto* payload = static_cast<const DropPayload*>(event.user.data1)) {
    const gfx::Point where =
        logical_position(context, event.user.windowID, payload->where);
    translated.push_back(
        {.window = event.user.windowID,
         .message = drop_data_message(payload->items, where, context.when)});
    translated.push_back(
        {.window = event.user.windowID,
         .message = drop_message(msg_drop_complete, where, context.when)});
  }
}

// The message of a mouse button going down or up.
Message mouse_button_message(const SDL_MouseButtonEvent& button,
                             const TranslationContext& context) {
  // "buttons" holds the buttons down after the event.
  const MouseButtons bit = button_bit(button.button);
  const MouseButtons buttons =
      button.down ? (context.buttons | bit) : (context.buttons & ~bit);
  Message message = mouse_message(
      button.down ? msg_mouse_down : msg_mouse_up,
      logical_position(context, button.windowID, {button.x, button.y}), buttons,
      context);
  if (button.down) {
    (void)message.add_int32("clicks", button.clicks);
  }
  return message;
}

// The message of the mouse wheel turning.
Message mouse_wheel_message(const SDL_MouseWheelEvent& wheel,
                            const TranslationContext& context) {
  // SDL counts upwards and to the right as positive; Haiku's
  // delta is positive downwards.
  const float flip = wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0F : 1.0F;
  Message message = stamped(msg_mouse_wheel_changed, context);
  (void)message.add_float("be:wheel_delta_x", flip * wheel.x);
  (void)message.add_float("be:wheel_delta_y", -flip * wheel.y);
  return message;
}

// The message of the key event at \a i; a text input event right after a
// key down is its text, and \a i moves past it.
Message key_message(std::span<const SDL_Event> events, std::size_t& i,
                    const TranslationContext& context) {
  const SDL_KeyboardEvent& key = events[i].key;
  Message message = stamped(key.down ? msg_key_down : msg_key_up, context);
  (void)message.add_int32("key", static_cast<std::int32_t>(key.scancode));
  std::string_view bytes;
  if (key.down && i + 1 < events.size() &&
      events[i + 1].type == SDL_EVENT_TEXT_INPUT &&
      events[i + 1].text.windowID == key.windowID &&
      events[i + 1].text.text != nullptr) {
    bytes = events[i + 1].text.text;
    i++;
  }
  SDL_Keymod held = key.mod;
#if !LIBNGUI_IS(OS_MACOS)
  // A key that typed text was no shortcut: on PC keyboards only AltGr types
  // with Alt or Ctrl held. SDL reports it as the right Alt under Windows
  // (Ctrl+Alt, which Windows takes for AltGr, as both), and the window would
  // keep the key as one with Command. Under X11 and Wayland AltGr is
  // SDL_KMOD_MODE, and SDL types no text with Alt or Ctrl.
  if (!bytes.empty()) {
    held = static_cast<SDL_Keymod>(held & ~(SDL_KMOD_ALT | SDL_KMOD_CTRL));
  }
#endif
  (void)add_modifiers(message, modifiers_of(held));
  // Keys that type no text carry Haiku's bytes, on key up as
  // well.
  if (bytes.empty()) {
    bytes = control_bytes(key.scancode);
  }
  // With Command, Control or Option held SDL types no text:
  // the key's character of the keyboard layout, as Haiku's
  // keymaps give it, so that shortcuts work.
  std::string character;
  if (bytes.empty() &&
      (key.mod & (SDL_KMOD_ALT | SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0 &&
      key.key >= 0x20 && key.key < 0x7f) {
    character = std::string(1, static_cast<char>(key.key));
    bytes = character;
  }
  (void)message.add_string("bytes", bytes);
  if (key.down) {
    (void)message.add_int32("be:key_repeat", key.repeat ? 1 : 0);
  }
  return message;
}

// The message of the input method's composed text changing.
Message text_editing_message(const SDL_TextEditingEvent& editing,
                             const TranslationContext& context) {
  // Haiku's B_INPUT_METHOD_EVENT: the composed text changed;
  // empty, the composition ended.
  const std::string_view text = editing.text != nullptr ? editing.text : "";
  Message message = stamped(msg_input_method_event, context);
  if (text.empty()) {
    (void)message.add_int32("be:opcode", input_method_stopped);
  } else {
    (void)message.add_int32("be:opcode", input_method_changed);
    (void)message.add_string("be:string", text);
    (void)message.add_bool("be:confirmed", false);
    // SDL counts characters, Haiku bytes
    const std::int32_t start = byte_offset(text, std::max(editing.start, 0));
    const std::int32_t end =
        editing.length > 0
            ? byte_offset(text, std::max(editing.start, 0) + editing.length)
            : start;
    (void)message.add_int32("be:selection", start);
    (void)message.add_int32("be:selection", end);
  }
  return message;
}

// The message of text typed without a key before it.
Message text_input_message(const SDL_TextInputEvent& text,
                           const TranslationContext& context) {
  // Text without a key before it: an input method or a
  // composed character.
  Message message = stamped(msg_key_down, context);
  (void)message.add_int32("key", 0);
  (void)add_modifiers(message, context.modifiers);
  (void)message.add_string("bytes", text.text != nullptr ? text.text : "");
  (void)message.add_int32("be:key_repeat", 0);
  return message;
}

// The message of a window's logical size changing.
Message window_resized_message(const SDL_WindowEvent& window,
                               const TranslationContext& context) {
  // The logical size; the pixel size follows from it and the
  // scale.
  gfx::Point size = logical_position(
      context, window.windowID,
      {static_cast<float>(window.data1), static_cast<float>(window.data2)});
  if (context.frame) {
    if (const std::optional<gfx::Rect> frame = context.frame(window.windowID)) {
      size = {frame->width(), frame->height()};
    }
  }
  Message message = stamped(msg_window_resized, context);
  (void)message.add_float("width", size.x);
  (void)message.add_float("height", size.y);
  (void)message.add_float(
      "be:scale", context.scale ? context.scale(window.windowID) : 1.0F);
  return message;
}

// The message of a window's pixel density changing without a resize, for
// the event \a index of \a events (a pixel size or display scale change):
// msg_window_resized with the size the window has and the new scale. None
// if a resize of the window is among \a events (its message carries the
// scale), if an earlier event of \a events gave this message, or if the
// window knows the scale.
std::optional<Message> rescaled_message(std::span<const SDL_Event> events,
                                        std::size_t index,
                                        const TranslationContext& context) {
  const SDL_WindowID id = events[index].window.windowID;
  for (std::size_t i = 0; i < events.size(); i++) {
    const SDL_Event& other = events[i];
    const bool resize = other.type == SDL_EVENT_WINDOW_RESIZED;
    const bool density = other.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                         other.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED;
    if ((resize || (density && i < index)) && other.window.windowID == id) {
      return std::nullopt;
    }
  }
  if (!context.rescaled) {
    return std::nullopt;
  }
  const std::optional<gfx::Size> size = context.rescaled(id);
  if (!size.has_value()) {
    return std::nullopt;
  }
  Message message = stamped(msg_window_resized, context);
  (void)message.add_float("width", size->w);
  (void)message.add_float("height", size->h);
  (void)message.add_float("be:scale", context.scale ? context.scale(id) : 1.0F);
  return message;
}

// The message of SDL's drop position, file, text or completion.
Message sdl_drop_message(const SDL_Event& event,
                         const TranslationContext& context) {
  // Files and text come one by one before the drop completes;
  // the window collects them.
  const SDL_DropEvent& drop = event.drop;
  std::uint32_t what = msg_drop_complete;
  if (event.type == SDL_EVENT_DROP_POSITION) {
    what = msg_drop_position;
  } else if (event.type == SDL_EVENT_DROP_FILE) {
    what = msg_drop_file;
  } else if (event.type == SDL_EVENT_DROP_TEXT) {
    what = msg_drop_text;
  }
  Message message = drop_message(
      what, logical_position(context, drop.windowID, {drop.x, drop.y}),
      context.when);
  if (drop.data != nullptr) {
    if (what == msg_drop_file) {
      (void)message.add_string("path", drop.data);
    } else if (what == msg_drop_text) {
      (void)message.add_string("text", drop.data);
    }
  }
  return message;
}

}  // namespace

std::vector<TranslatedEvent> translate(std::span<const SDL_Event> events,
                                       const TranslationContext& context) {
  std::vector<TranslatedEvent> translated;
  for (std::size_t i = 0; i < events.size(); i++) {
    const SDL_Event& event = events[i];
    // a drop with all its data: drop_data, then msg_drop_complete
    if (context.drop_data != 0 && event.type == context.drop_data) {
      append_drop_payload(event, context, translated);
      continue;
    }
    switch (event.type) {
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP:
        translated.push_back(
            {.window = event.button.windowID,
             .message = mouse_button_message(event.button, context)});
        break;
      case SDL_EVENT_MOUSE_MOTION: {
        const SDL_MouseMotionEvent& motion = event.motion;
        translated.push_back(
            {.window = motion.windowID,
             .message = mouse_message(msg_mouse_moved,
                                      logical_position(context, motion.windowID,
                                                       {motion.x, motion.y}),
                                      buttons_of(motion.state), context)});
        break;
      }
      case SDL_EVENT_MOUSE_WHEEL:
        translated.push_back(
            {.window = event.wheel.windowID,
             .message = mouse_wheel_message(event.wheel, context)});
        break;
      case SDL_EVENT_KEY_DOWN:
      case SDL_EVENT_KEY_UP:
        // \a event stays the key event when key_message() moves \a i on
        translated.push_back({.window = event.key.windowID,
                              .message = key_message(events, i, context)});
        break;
      case SDL_EVENT_TEXT_EDITING:
        translated.push_back(
            {.window = event.edit.windowID,
             .message = text_editing_message(event.edit, context)});
        break;
      case SDL_EVENT_TEXT_INPUT:
        translated.push_back(
            {.window = event.text.windowID,
             .message = text_input_message(event.text, context)});
        break;
      case SDL_EVENT_WINDOW_RESIZED:
        translated.push_back(
            {.window = event.window.windowID,
             .message = window_resized_message(event.window, context)});
        break;
      case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
      case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        if (std::optional<Message> message =
                rescaled_message(events, i, context)) {
          translated.push_back({.window = event.window.windowID,
                                .message = std::move(*message)});
        }
        break;
      case SDL_EVENT_WINDOW_MOVED: {
        const SDL_WindowEvent& window = event.window;
        Message message = stamped(msg_window_moved, context);
        gfx::Point where = {static_cast<float>(window.data1),
                            static_cast<float>(window.data2)};
        if (context.frame) {
          if (const std::optional<gfx::Rect> frame =
                  context.frame(window.windowID)) {
            where = {frame->x0, frame->y0};
          }
        }
        (void)message.add_point("where", where);
        translated.push_back(
            {.window = window.windowID, .message = std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_FOCUS_GAINED:
      case SDL_EVENT_WINDOW_FOCUS_LOST: {
        Message message = stamped(msg_window_activated, context);
        (void)message.add_bool("active",
                               event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
        translated.push_back(
            {.window = event.window.windowID, .message = std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_MINIMIZED:
      case SDL_EVENT_WINDOW_RESTORED:
      case SDL_EVENT_WINDOW_MAXIMIZED: {
        // back from minimized as a normal or a maximized window; the
        // window ignores "false" when it was not minimized
        Message message = stamped(msg_minimize, context);
        (void)message.add_bool("minimize",
                               event.type == SDL_EVENT_WINDOW_MINIMIZED);
        (void)message.add_bool(reported_field, true);
        translated.push_back(
            {.window = event.window.windowID, .message = std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
        Message message = mouse_message(msg_mouse_moved, {-1, -1}, {}, context);
        (void)message.add_bool("be:exited", true);
        translated.push_back(
            {.window = event.window.windowID, .message = std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED: {
        // the user's request, which a window that is not closable ignores
        Message message = stamped(msg_quit_requested, context);
        (void)message.add_bool(user_close_field, true);
        translated.push_back(
            {.window = event.window.windowID, .message = std::move(message)});
        break;
      }
      case SDL_EVENT_DROP_BEGIN:
        translated.push_back({.window = event.drop.windowID,
                              .message = stamped(msg_drop_begin, context)});
        break;
      case SDL_EVENT_DROP_POSITION:
      case SDL_EVENT_DROP_FILE:
      case SDL_EVENT_DROP_TEXT:
      case SDL_EVENT_DROP_COMPLETE:
        translated.push_back({.window = event.drop.windowID,
                              .message = sdl_drop_message(event, context)});
        break;
      case SDL_EVENT_QUIT:
        // SIGINT, SIGTERM or the session ending: the application is
        // asked to quit (Haiku: B_QUIT_REQUESTED to be_app), and with
        // it its windows
        translated.push_back({.window = application_event,
                              .message = stamped(msg_quit_requested, context)});
        break;
      case SDL_EVENT_SYSTEM_THEME_CHANGED:
        // the user switched the system to light or dark:
        // the application takes its colors anew
        translated.push_back(
            {.window = application_event,
             .message = stamped(extension::system_colors_changed, context)});
        break;
      default:
        break;
    }
  }
  return translated;
}

void own_event_string(SDL_Event& event, std::deque<std::string>& copies) {
  const auto own = [&copies](const char*& text) {
    if (text != nullptr) {
      text = copies.emplace_back(text).c_str();
    }
  };
  switch (event.type) {
    case SDL_EVENT_TEXT_EDITING:
      own(event.edit.text);
      break;
    case SDL_EVENT_TEXT_INPUT:
      own(event.text.text);
      break;
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_POSITION:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT:
    case SDL_EVENT_DROP_COMPLETE:
      own(event.drop.data);
      break;
    default:
      break;
  }
}

}  // namespace ngui::platform::details
