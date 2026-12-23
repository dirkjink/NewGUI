/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The mouse cursors of SdlPlatform.

#include <libngui/platform/extension/platform.hpp>
#include <libngui/standard_cursor.hpp>

#include <SDL3/SDL.h>

#include <map>

namespace ngui::platform::details {

// The cursors made so far: the system's by StandardCursor, and the image
// cursor shown last. On the main thread only; destroy() before SDL_Quit().
class CursorCache {
 public:
  // Shows \a shape.
  void apply(const extension::CursorSpec& shape);
  // Frees the cursors.
  void destroy();

 private:
  void set(const extension::CursorSpec& shape);
  // The SDL cursor of \a id, made on first use; nullptr if SDL has none.
  SDL_Cursor* system_cursor(StandardCursor id);

  std::map<StandardCursor, SDL_Cursor*> system_cursors_;
  SDL_Cursor* image_cursor_ = nullptr;
};

}  // namespace ngui::platform::details
