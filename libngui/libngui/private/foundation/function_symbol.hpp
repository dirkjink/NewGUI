/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <type_traits>

namespace ngui::details {

// \a symbol, the address of a function a library looked up by its name
// (dlsym(), GetProcAddress(), SDL_GL_GetProcAddress(), eglGetProcAddress()),
// as a pointer to the function's type, which the caller knows from the
// name. POSIX lets a function's address pass through dlsym()'s void*.
template <typename Function, typename Symbol>
Function function_from_symbol(Symbol symbol) {
  static_assert(std::is_function_v<std::remove_pointer_t<Function>>);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<Function>(symbol);
}

}  // namespace ngui::details
