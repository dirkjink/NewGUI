// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The translation of SDL's events into NewGUI's messages:
// pure functions over a batch of events, so that tests can feed them
// events without a window system. The messages of a drag are made here for
// all systems, for OLE's drop target, too, which sends them itself.

#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ngui::platform::details {

// A message for the window \a window, or for the application if it is 0
// (application_event).
struct TranslatedEvent {
  SDL_WindowID window;
  Message message;
};

// The "window" of a message for the application: SDL counts its windows
// from 1.
inline constexpr SDL_WindowID application_event = 0;

// What the translation needs to know beyond the events.
struct TranslationContext {
  Clock::Time when{};
  ModifierFlags modifiers;                   // for mouse events
  MouseButtons buttons;                      // the mouse buttons down
  std::function<float(SDL_WindowID)> scale;  // device pixels per logical pixel
  std::uint32_t drop_data = 0;               // the event type of a DropPayload,
                                             // 0 for none
  // SDL's units per logical pixel (ADR-165): SDL's positions and sizes are
  // divided by it; 1 without the function
  std::function<float(SDL_WindowID)> interface_scale;
  // The window's content area as it is now, in logical pixels on the
  // desktop; nullopt for none. Without the function, SDL's own numbers count.
  std::function<std::optional<gfx::Rect>(SDL_WindowID)> frame;
  // The logical size of a window whose scale is not the one it was told
  // last; nullopt for a window that knows its scale, and for none.
  std::function<std::optional<gfx::Size>(SDL_WindowID)> rescaled;
};

ModifierFlags modifiers_of(SDL_Keymod modifiers);
MouseButtons buttons_of(SDL_MouseButtonFlags buttons);

// A message of a drag over a window: \a what is msg_drop_begin,
// msg_drop_position or msg_drop_complete, \a where the point of the window's
// content in logical pixels.
Message drop_message(std::uint32_t what, gfx::Point where, Clock::Time when);

// The message of a drop with all its data (extension::drop_data): each of
// \a items under its MIME type.
Message drop_data_message(std::span<const extension::DragItem> items,
                          gfx::Point where, Clock::Time when);

// The messages of \a events, in order, their positions and sizes in logical
// pixels. A key down followed by the text it
// typed becomes one msg_key_down with "bytes"; text on its own becomes a
// msg_key_down with key 0. A change of a window's pixel size or display
// scale becomes a msg_window_resized with the size the window has and the new
// scale, once per window, if the window does not know that scale
// (TranslationContext::rescaled) and no resize among \a events tells it: SDL
// sends no resize when only the density changes (the window moved to a
// screen of another scale). Events NewGUI does not use are left out.
std::vector<TranslatedEvent> translate(std::span<const SDL_Event> events,
                                       const TranslationContext& context);

// Copies the string \a event points to (typed or composed text, a dropped
// file or text) into \a copies and makes the event point to the copy. SDL
// frees the strings of its events the next time it pumps events, which
// whatever runs between taking an event and translating it may do; the copy
// lives as long as \a copies, whose elements stay where they are.
void own_event_string(SDL_Event& event, std::deque<std::string>& copies);

}  // namespace ngui::platform::details
