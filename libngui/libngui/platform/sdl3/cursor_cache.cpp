/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/private/cursor_cache.hpp>

#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>
#include <libngui/standard_cursor.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ngui::platform::details {

namespace {

// A coordinate of a cursor's hot spot within its image of \a size pixels,
// 0 for NaN and infinity: the image may be a caller's own (Cursor keeps its
// hot spot in the image).
int hotspot_of(float value, std::int32_t size) {
  if (!std::isfinite(value)) {
    return 0;
  }
  return static_cast<int>(
      std::clamp(value, 0.0F, static_cast<float>(size - 1)));
}

// The nearest SDL cursor of a StandardCursor value; the arrow for a value
// that is none. Without a default, so that the compiler asks for a place
// here when StandardCursor gets a new enumerator (-Wswitch).
SDL_SystemCursor system_cursor_for(StandardCursor id) {
  switch (id) {
    case StandardCursor::i_beam:
    case StandardCursor::i_beam_horizontal:
      return SDL_SYSTEM_CURSOR_TEXT;
    case StandardCursor::cross_hair:
      return SDL_SYSTEM_CURSOR_CROSSHAIR;
    case StandardCursor::follow_link:
      return SDL_SYSTEM_CURSOR_POINTER;
    case StandardCursor::grab:
    case StandardCursor::grabbing:
    case StandardCursor::move:
      return SDL_SYSTEM_CURSOR_MOVE;
    case StandardCursor::not_allowed:
      return SDL_SYSTEM_CURSOR_NOT_ALLOWED;
    case StandardCursor::progress:
      return SDL_SYSTEM_CURSOR_PROGRESS;
    case StandardCursor::resize_north:
      return SDL_SYSTEM_CURSOR_N_RESIZE;
    case StandardCursor::resize_east:
      return SDL_SYSTEM_CURSOR_E_RESIZE;
    case StandardCursor::resize_south:
      return SDL_SYSTEM_CURSOR_S_RESIZE;
    case StandardCursor::resize_west:
      return SDL_SYSTEM_CURSOR_W_RESIZE;
    case StandardCursor::resize_north_east:
      return SDL_SYSTEM_CURSOR_NE_RESIZE;
    case StandardCursor::resize_north_west:
      return SDL_SYSTEM_CURSOR_NW_RESIZE;
    case StandardCursor::resize_south_east:
      return SDL_SYSTEM_CURSOR_SE_RESIZE;
    case StandardCursor::resize_south_west:
      return SDL_SYSTEM_CURSOR_SW_RESIZE;
    case StandardCursor::resize_north_south:
      return SDL_SYSTEM_CURSOR_NS_RESIZE;
    case StandardCursor::resize_east_west:
      return SDL_SYSTEM_CURSOR_EW_RESIZE;
    case StandardCursor::resize_north_east_south_west:
      return SDL_SYSTEM_CURSOR_NESW_RESIZE;
    case StandardCursor::resize_north_west_south_east:
      return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
    case StandardCursor::system_default:
    // SDL has no context menu, copy, link, help or zoom cursor
    case StandardCursor::context_menu:
    case StandardCursor::copy:
    case StandardCursor::help:
    case StandardCursor::zoom_in:
    case StandardCursor::zoom_out:
    case StandardCursor::create_link:
    // never asked here: system_cursor() shows a transparent pixel for it
    case StandardCursor::no_cursor:
      return SDL_SYSTEM_CURSOR_DEFAULT;
  }
  return SDL_SYSTEM_CURSOR_DEFAULT;
}

}  // namespace

void CursorCache::apply(const extension::CursorSpec& shape) {
  set(shape);
  // a drag to other applications keeps its cursor
  show_system_drag_cursor();
}

void CursorCache::set(const extension::CursorSpec& shape) {
  if (shape.image != nullptr) {
    const extension::CursorImage& image = *shape.image;
    if (image.width <= 0 || image.height <= 0 ||
        image.rgba.size() != static_cast<std::size_t>(image.width) *
                                 static_cast<std::size_t>(image.height) * 4) {
      return;
    }
    std::vector<std::uint8_t> pixels = image.rgba;
    SDL_Surface* surface =
        SDL_CreateSurfaceFrom(image.width, image.height, SDL_PIXELFORMAT_RGBA32,
                              pixels.data(), image.width * 4);
    if (surface == nullptr) {
      return;
    }
    SDL_Cursor* cursor =
        SDL_CreateColorCursor(surface, hotspot_of(image.hotspot.x, image.width),
                              hotspot_of(image.hotspot.y, image.height));
    SDL_DestroySurface(surface);
    if (cursor == nullptr) {
      return;
    }
    SDL_SetCursor(cursor);
    if (image_cursor_ != nullptr) {
      SDL_DestroyCursor(image_cursor_);
    }
    image_cursor_ = cursor;
    return;
  }
  if (SDL_Cursor* cursor = system_cursor(shape.system)) {
    SDL_SetCursor(cursor);
  }
}

SDL_Cursor* CursorCache::system_cursor(StandardCursor id) {
  const auto found = system_cursors_.find(id);
  if (found != system_cursors_.end()) {
    return found->second;
  }
  SDL_Cursor* cursor = nullptr;
  if (id == StandardCursor::no_cursor) {
    // a transparent pixel (SDL has no such system cursor; hiding it
    // would mix with hide_cursor())
    std::array<std::uint8_t, 4> clear = {0, 0, 0, 0};
    SDL_Surface* surface =
        SDL_CreateSurfaceFrom(1, 1, SDL_PIXELFORMAT_RGBA32, clear.data(), 4);
    if (surface != nullptr) {
      cursor = SDL_CreateColorCursor(surface, 0, 0);
      SDL_DestroySurface(surface);
    }
  } else {
    cursor = SDL_CreateSystemCursor(system_cursor_for(id));
  }
  if (cursor != nullptr) {
    system_cursors_[id] = cursor;
  }
  return cursor;
}

void CursorCache::destroy() {
  for (const auto& [id, cursor] : system_cursors_) {
    SDL_DestroyCursor(cursor);
  }
  system_cursors_.clear();
  if (image_cursor_ != nullptr) {
    SDL_DestroyCursor(image_cursor_);
  }
  image_cursor_ = nullptr;
}

}  // namespace ngui::platform::details
