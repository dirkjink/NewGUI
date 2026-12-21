/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The functions of sdl_native_window.cpp that the other parts of
// SdlPlatform call; each is described where it is defined.

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

namespace ngui::platform::details {

gfx::extension::NativeWindow native_of(SDL_Window* window);
void update_geometry(WindowState& state);
bool screen_of(WindowState& state);
bool can_restack(gfx::extension::NativeWindow::Kind kind);
bool stack_behind(const gfx::extension::NativeWindow& window,
                  std::uintptr_t sibling);
SDL_HitTestResult SDLCALL frame_hit_test(SDL_Window* window,
                                         const SDL_Point* area, void* data);
SDL_FunctionPointer gl_proc_address(const char* name);
void apply_input_shape(SDL_Window* window, const std::vector<gfx::Rect>& input);
void show_frame(WindowState& state);

}  // namespace ngui::platform::details
