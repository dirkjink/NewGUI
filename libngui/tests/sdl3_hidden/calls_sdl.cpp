/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A program that must not link (SdlHiddenTest): it uses ngui::sdl3 and calls
// SDL itself, declared by hand as no SDL header reaches it. Not built with
// the rest (EXCLUDE_FROM_ALL); the test builds it.
// Not a test: the input of SdlHiddenTest, which builds it.
#include <libngui/platform/sdl_platform.hpp>

#include <cstdint>

// NOLINTNEXTLINE(readability-identifier-naming): SDL's name
extern "C" bool SDL_Init(std::uint32_t flags);

int main() {
  const bool platform = ngui::platform::SdlPlatform::create().has_value();
  return platform && SDL_Init(0) ? 0 : 1;
}
