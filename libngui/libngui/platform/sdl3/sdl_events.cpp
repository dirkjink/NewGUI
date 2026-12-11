/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/private/sdl_events.hpp>

#include <SDL3/SDL_mouse.h>

#include <algorithm>
#include <string>
#include <string_view>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/platform/sdl_platform.hpp>

#include <libngui/platform/sdl3/private/drop_payload.hpp>

namespace ngui::platform::details {

namespace {

// The byte of a key that types no text, as Haiku's B_ENTER ...; empty for
// the others. By scancode, since these keys do not depend on the layout.
std::string_view control_bytes(SDL_Scancode scancode) {
  static constexpr char bytes[] = {
      keys::kEnter,     keys::kTab,        keys::kBackspace,  keys::kEscape,
      keys::kLeftArrow, keys::kRightArrow, keys::kUpArrow,    keys::kDownArrow,
      keys::kInsert,    keys::kDelete,     keys::kHome,       keys::kEnd,
      keys::kPageUp,    keys::kPageDown,   keys::kFunctionKey};
  const auto byte = [](int index) {
    return std::string_view(&bytes[index], 1);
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

BMessage stamped(std::uint32_t what, const TranslationContext& context) {
  BMessage message(what);
  (void)message.AddInt64("when", context.when.count());
  return message;
}

BMessage mouse_message(std::uint32_t what, float x, float y,
                       std::int32_t buttons,
                       const TranslationContext& context) {
  BMessage message = stamped(what, context);
  (void)message.AddPoint("where", {x, y});
  (void)message.AddInt32("buttons", buttons);
  (void)message.AddInt32("modifiers",
                         static_cast<std::int32_t>(context.modifiers));
  return message;
}

std::int32_t button_bit(std::uint8_t button) {
  switch (button) {
    case SDL_BUTTON_LEFT:
      return 1;
    case SDL_BUTTON_RIGHT:
      return 2;
    case SDL_BUTTON_MIDDLE:
      return 4;
    default:
      return 0;
  }
}

}  // namespace

// The byte offset of a character (internal).
static std::int32_t byte_offset(std::string_view text,
                                std::int32_t characters) {
  // the byte offset of the character \a characters of UTF-8 \a text (its
  // end if there are fewer)
  std::int32_t count = 0;
  for (std::size_t i = 0; i < text.size(); i++) {
    if ((static_cast<unsigned char>(text[i]) & 0xc0) == 0x80) {
      continue;
    }
    if (count == characters) {
      return static_cast<std::int32_t>(i);
    }
    count++;
  }
  return static_cast<std::int32_t>(text.size());
}

std::uint32_t modifiers_of(SDL_Keymod modifiers) {
#ifdef __APPLE__
  // Mac keyboards: Cmd (SDL's GUI) is Command and Option (SDL's Alt) is
  // Option, as in Haiku's keymaps for them; Ctrl is Control.
  const auto command = static_cast<SDL_Keymod>(SDL_KMOD_GUI);
  const auto control = static_cast<SDL_Keymod>(SDL_KMOD_CTRL);
  const auto option = static_cast<SDL_Keymod>(SDL_KMOD_ALT);
#else
  // PC keyboards: Alt is Command and Ctrl Control, as in Haiku's default
  // keymap; with BCommandKey::Control the two swap, as usual under Windows
  // and Linux (BApplication::SetCommandKey()). The Windows or Super key is
  // Option.
  const bool ctrl_is_command =
      BApplication::CommandKey() == BCommandKey::Control;
  const auto command =
      static_cast<SDL_Keymod>(ctrl_is_command ? SDL_KMOD_CTRL : SDL_KMOD_ALT);
  const auto control =
      static_cast<SDL_Keymod>(ctrl_is_command ? SDL_KMOD_ALT : SDL_KMOD_CTRL);
  const auto option = static_cast<SDL_Keymod>(SDL_KMOD_GUI);
#endif
  BModifierFlags flags;
  if ((modifiers & SDL_KMOD_SHIFT) != 0) {
    flags.Set(BModifier::Shift);
  }
  if ((modifiers & command) != 0) {
    flags.Set(BModifier::Command);
  }
  if ((modifiers & control) != 0) {
    flags.Set(BModifier::Control);
  }
  if ((modifiers & option) != 0) {
    flags.Set(BModifier::Option);
  }
  if ((modifiers & SDL_KMOD_CAPS) != 0) {
    flags.Set(BModifier::CapsLock);
  }
  if ((modifiers & SDL_KMOD_NUM) != 0) {
    flags.Set(BModifier::NumLock);
  }
  if ((modifiers & SDL_KMOD_SCROLL) != 0) {
    flags.Set(BModifier::ScrollLock);
  }
  return flags.Raw();
}

std::int32_t buttons_of(SDL_MouseButtonFlags buttons) {
  std::int32_t bits = 0;
  if ((buttons & SDL_BUTTON_LMASK) != 0) {
    bits |= 1;
  }
  if ((buttons & SDL_BUTTON_RMASK) != 0) {
    bits |= 2;
  }
  if ((buttons & SDL_BUTTON_MMASK) != 0) {
    bits |= 4;
  }
  return bits;
}

std::vector<TranslatedEvent> translate(std::span<const SDL_Event> events,
                                       const TranslationContext& context) {
  std::vector<TranslatedEvent> translated;
  for (std::size_t i = 0; i < events.size(); i++) {
    const SDL_Event& event = events[i];
    // a drop with all its data: drop_data, then kDropComplete
    if (context.drop_data != 0 && event.type == context.drop_data) {
      if (const auto* payload =
              static_cast<const DropPayload*>(event.user.data1)) {
        BMessage data = stamped(extension::drop_data, context);
        (void)data.AddPoint("where", payload->where);
        for (const extension::DragItem& item : payload->items) {
          (void)data.AddData(item.type, BTypeCode::Mime, item.data);
        }
        translated.push_back({event.user.windowID, std::move(data)});
        BMessage complete = stamped(kDropComplete, context);
        (void)complete.AddPoint("where", payload->where);
        translated.push_back({event.user.windowID, std::move(complete)});
      }
      continue;
    }
    switch (event.type) {
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP: {
        const SDL_MouseButtonEvent& button = event.button;
        // "buttons" holds the buttons down after the event.
        const std::int32_t bit = button_bit(button.button);
        const std::int32_t buttons =
            button.down ? (context.buttons | bit) : (context.buttons & ~bit);
        BMessage message = mouse_message(button.down ? kMouseDown : kMouseUp,
                                         button.x, button.y, buttons, context);
        if (button.down) {
          (void)message.AddInt32("clicks", button.clicks);
        }
        translated.push_back({button.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_MOUSE_MOTION: {
        const SDL_MouseMotionEvent& motion = event.motion;
        translated.push_back(
            {motion.windowID,
             mouse_message(kMouseMoved, motion.x, motion.y,
                           buttons_of(motion.state), context)});
        break;
      }
      case SDL_EVENT_MOUSE_WHEEL: {
        const SDL_MouseWheelEvent& wheel = event.wheel;
        // SDL counts upwards and to the right as positive; Haiku's
        // delta is positive downwards.
        const float flip =
            wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
        BMessage message = stamped(kMouseWheelChanged, context);
        (void)message.AddFloat("be:wheel_delta_x", flip * wheel.x);
        (void)message.AddFloat("be:wheel_delta_y", -flip * wheel.y);
        translated.push_back({wheel.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_KEY_DOWN:
      case SDL_EVENT_KEY_UP: {
        const SDL_KeyboardEvent& key = event.key;
        BMessage message = stamped(key.down ? kKeyDown : kKeyUp, context);
        (void)message.AddInt32("key", static_cast<std::int32_t>(key.scancode));
        (void)message.AddInt32(
            "modifiers", static_cast<std::int32_t>(modifiers_of(key.mod)));
        std::string_view bytes;
        if (key.down && i + 1 < events.size() &&
            events[i + 1].type == SDL_EVENT_TEXT_INPUT &&
            events[i + 1].text.windowID == key.windowID &&
            events[i + 1].text.text != nullptr) {
          bytes = events[i + 1].text.text;
          i++;
        }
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
        (void)message.AddString("bytes", bytes);
        if (key.down) {
          (void)message.AddInt32("be:key_repeat", key.repeat ? 1 : 0);
        }
        translated.push_back({key.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_TEXT_EDITING: {
        // Haiku's B_INPUT_METHOD_EVENT: the composed text changed;
        // empty, the composition ended.
        const SDL_TextEditingEvent& editing = event.edit;
        const std::string_view text =
            editing.text != nullptr ? editing.text : "";
        BMessage message = stamped(kInputMethodEvent, context);
        if (text.empty()) {
          (void)message.AddInt32("be:opcode", kInputMethodStopped);
        } else {
          (void)message.AddInt32("be:opcode", kInputMethodChanged);
          (void)message.AddString("be:string", text);
          (void)message.AddBool("be:confirmed", false);
          // SDL counts characters, Haiku bytes
          const std::int32_t start =
              byte_offset(text, std::max(editing.start, 0));
          const std::int32_t end =
              editing.length > 0
                  ? byte_offset(text,
                                std::max(editing.start, 0) + editing.length)
                  : start;
          (void)message.AddInt32("be:selection", start);
          (void)message.AddInt32("be:selection", end);
        }
        translated.push_back({editing.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_TEXT_INPUT: {
        // Text without a key before it: an input method or a
        // composed character.
        const SDL_TextInputEvent& text = event.text;
        BMessage message = stamped(kKeyDown, context);
        (void)message.AddInt32("key", 0);
        (void)message.AddInt32("modifiers",
                               static_cast<std::int32_t>(context.modifiers));
        (void)message.AddString("bytes", text.text != nullptr ? text.text : "");
        (void)message.AddInt32("be:key_repeat", 0);
        translated.push_back({text.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_RESIZED: {
        // The logical size; the pixel size follows from it and the
        // scale.
        const SDL_WindowEvent& window = event.window;
        BMessage message = stamped(kWindowResized, context);
        (void)message.AddFloat("width", static_cast<float>(window.data1));
        (void)message.AddFloat("height", static_cast<float>(window.data2));
        (void)message.AddFloat(
            "be:scale", context.scale ? context.scale(window.windowID) : 1.0f);
        translated.push_back({window.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_MOVED: {
        const SDL_WindowEvent& window = event.window;
        BMessage message = stamped(kWindowMoved, context);
        (void)message.AddPoint("where", {static_cast<float>(window.data1),
                                         static_cast<float>(window.data2)});
        translated.push_back({window.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_FOCUS_GAINED:
      case SDL_EVENT_WINDOW_FOCUS_LOST: {
        BMessage message = stamped(kWindowActivated, context);
        (void)message.AddBool("active",
                              event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
        translated.push_back({event.window.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_MINIMIZED:
      case SDL_EVENT_WINDOW_RESTORED:
      case SDL_EVENT_WINDOW_MAXIMIZED: {
        // back from minimized as a normal or a maximized window; the
        // window ignores "false" when it was not minimized
        BMessage message = stamped(kMinimize, context);
        (void)message.AddBool("minimize",
                              event.type == SDL_EVENT_WINDOW_MINIMIZED);
        translated.push_back({event.window.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
        BMessage message = mouse_message(kMouseMoved, -1, -1, 0, context);
        (void)message.AddBool("be:exited", true);
        translated.push_back({event.window.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        translated.push_back(
            {event.window.windowID, stamped(kQuitRequested, context)});
        break;
      case SDL_EVENT_DROP_BEGIN:
        translated.push_back(
            {event.drop.windowID, stamped(kDropBegin, context)});
        break;
      case SDL_EVENT_DROP_POSITION:
      case SDL_EVENT_DROP_FILE:
      case SDL_EVENT_DROP_TEXT:
      case SDL_EVENT_DROP_COMPLETE: {
        // Files and text come one by one before the drop completes;
        // the window collects them (module P2).
        const SDL_DropEvent& drop = event.drop;
        std::uint32_t what = kDropComplete;
        if (event.type == SDL_EVENT_DROP_POSITION) {
          what = kDropPosition;
        } else if (event.type == SDL_EVENT_DROP_FILE) {
          what = kDropFile;
        } else if (event.type == SDL_EVENT_DROP_TEXT) {
          what = kDropText;
        }
        BMessage message = stamped(what, context);
        (void)message.AddPoint("where", {drop.x, drop.y});
        if (drop.data != nullptr) {
          if (what == kDropFile) {
            (void)message.AddString("path", drop.data);
          } else if (what == kDropText) {
            (void)message.AddString("text", drop.data);
          }
        }
        translated.push_back({drop.windowID, std::move(message)});
        break;
      }
      case SDL_EVENT_QUIT:
        // SIGINT, SIGTERM or the session ending: the application is
        // asked to quit (Haiku: B_QUIT_REQUESTED to be_app), and with
        // it its windows
        translated.push_back(
            {application_event, stamped(kQuitRequested, context)});
        break;
      case SDL_EVENT_SYSTEM_THEME_CHANGED:
        // the user switched the system to light or dark (module G6):
        // the application takes its colors anew
        translated.push_back(
            {application_event,
             stamped(extension::system_colors_changed, context)});
        break;
      default:
        break;
    }
  }
  return translated;
}

}  // namespace ngui::platform::details
