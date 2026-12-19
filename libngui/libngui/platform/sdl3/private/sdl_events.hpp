/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The translation of SDL's events into NewGUI's messages:
// pure functions over a batch of events, so that tests can feed them
// events without a window system.

#include <libngui/clock.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/message.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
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
  std::uint32_t modifiers = 0;  // for mouse events, as Modifier bits
  std::int32_t buttons = 0;     // the mouse buttons down, as "buttons"
  std::function<float(SDL_WindowID)> scale;  // device pixels per logical pixel
  std::uint32_t drop_data = 0;               // the event type of a DropPayload,
                                             // 0 for none
  // The logical size of a window whose scale is not the one it was told
  // last; nullopt for a window that knows its scale, and for none.
  std::function<std::optional<gfx::Size>(SDL_WindowID)> rescaled;
};

std::uint32_t modifiers_of(SDL_Keymod modifiers);
std::int32_t buttons_of(SDL_MouseButtonFlags buttons);

// The messages of \a events, in order. A key down followed by the text it
// typed becomes one msg_key_down with "bytes"; text on its own becomes a
// msg_key_down with key 0. A change of a window's pixel size or display
// scale becomes a msg_window_resized with the size the window has and the new
// scale, once per window, if the window does not know that scale
// (TranslationContext::rescaled) and no resize among \a events tells it: SDL
// sends no resize when only the density changes (the window moved to a
// screen of another scale). Events NewGUI does not use are left out.
std::vector<TranslatedEvent> translate(std::span<const SDL_Event> events,
                                       const TranslationContext& context);

}  // namespace ngui::platform::details
