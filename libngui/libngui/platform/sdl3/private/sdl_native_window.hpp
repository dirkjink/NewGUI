// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The functions of sdl_native_window.cpp that the other parts of
// SdlPlatform call; each is described where it is defined.

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/private/interface_scale.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>

#include <SDL3/SDL.h>

#include <string_view>
#include <vector>

namespace ngui::platform::details {

gfx::extension::NativeWindow native_of(SDL_Window* window);
float pixel_density_of(SDL_Window* window);
float system_scale_of(SDL_Window* window);
DesktopScale desktop_scale_of(SDL_DisplayID display, float user);
DesktopScale desktop_scale_for(const gfx::Rect& frame, float user);
float current_interface_scale(const WindowState& state);
void update_geometry(WindowState& state);
void apply_size_limits(const WindowState& state);
void place_window(const WindowState& state);
void keep_logical_size(const WindowState& state);
void fit_on_screen(WindowState& state);
bool screen_of(WindowState& state);
SDL_HitTestResult SDLCALL frame_hit_test(SDL_Window* window,
                                         const SDL_Point* area,
                                         void* data) noexcept;
SDL_FunctionPointer gl_proc_address(const char* name);
void apply_input_shape(SDL_Window* window, const std::vector<gfx::Rect>& input);
void show_frame(WindowState& state);

// Reports once per window that its frames cannot be shown, and \a reason; on
// the main thread, without WindowState::lock.
void report_show_failure(WindowState& state, std::string_view reason);

}  // namespace ngui::platform::details
