// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// What the other parts of SdlPlatform use of sdl_gpu.cpp: GpuWindow and
// the functions below, each described where it is defined.

#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>

#include <SDL3/SDL.h>

#include <expected>
#include <string>

namespace ngui::platform::details {

class PlatformState;

// Phase G: a window with an OpenGL context and a GPU surface over it, or
// why there is none; on the main thread.
struct GpuWindow {
  SDL_Window* window = nullptr;
  SDL_GLContext gl = nullptr;
  gfx::extension::SurfaceRef surface;
};

void show_gpu_frame(PlatformState& platform, WindowState& state);
void show_gpu_frame_again(PlatformState& platform, WindowState& state);
std::expected<extension::ShownFrame, Error> read_gpu_frame(
    PlatformState& platform, WindowState& state);
std::expected<GpuWindow, std::string> make_gpu_window(PlatformState& platform,
                                                      const std::string& title,
                                                      SDL_Point size,
                                                      SDL_WindowFlags flags);

}  // namespace ngui::platform::details
