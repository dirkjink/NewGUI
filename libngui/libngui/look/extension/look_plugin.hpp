/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief What a look plugin exports, and the macro that marks it.

// Looks as plugins (specification 18.6, module M17c): what a plugin defines
// and what the toolkit checks before it uses one.

#include <libngui/look/control_look.hpp>
#include <libngui/version.hpp>

#include <cstdint>
#include <memory>
#include <string>

/// Marks a function a look plugin exports with C linkage.
#if defined(_WIN32)
#  define LIBNGUI_LOOK_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#  define LIBNGUI_LOOK_PLUGIN_EXPORT \
    extern "C" __attribute__((visibility("default")))
#endif

namespace ngui::look::extension {

/// What a look plugin and the toolkit that loads it must have in common: the
/// toolkit's major and minor version, the compiler and its major version, the
/// standard library and, with MSVC, the runtime library and the iterator debug
/// level. The interface between them is made of C++ vtables (specification
/// 18.6), so they must be built alike; the loader refuses a plugin whose key
/// differs (LookRegistry::load_plugin()).
///
/// Each side computes the key with the compiler it is built with, which is why
/// this function is inline.
/// \return The key, for example `ngui 0.1; gcc 14; libstdc++`.
[[nodiscard]] inline std::string look_plugin_build_key() {
  std::string key = "ngui " + std::to_string(version_major) + "." +
                    std::to_string(version_minor);
#if defined(__clang__)
  key += "; clang " + std::to_string(__clang_major__);
#elif defined(__GNUC__)
  key += "; gcc " + std::to_string(__GNUC__);
#elif defined(_MSC_VER)
  key += "; msvc " + std::to_string(_MSC_VER / 100);
#else
  key += "; unknown compiler";
#endif
#if defined(_LIBCPP_VERSION)
  key += "; libc++";
#elif defined(__GLIBCXX__)
  key += "; libstdc++";
#elif defined(_MSVC_STL_VERSION)
  key += "; msvc stl";
#endif
#if defined(_MSC_VER)
#  if defined(_DLL)
  key += "; dynamic runtime";
#  else
  key += "; static runtime";
#  endif
  key += "; iterator debug " + std::to_string(_ITERATOR_DEBUG_LEVEL);
#endif
  return key;
}

}  // namespace ngui::look::extension

/// Defines the functions a look plugin exports (specification 18.6), with
/// \a create, a function without arguments that returns a new look as
/// `ngui::look::ControlLook*` (the plugin interface is a C one, so the look
/// crosses it as a raw pointer):
///
/// \code
/// ngui::look::ControlLook* create_my_look() {
///   return std::make_unique<MyLook>().release();
/// }
/// LIBNGUI_LOOK_PLUGIN(create_my_look)
/// \endcode
///
/// - `ngui_create_control_look(interface_version)` makes the look, or gives
///   nullptr if `interface_version` is not ControlLook::interface_version
///   (rule L12) or \a create throws.
/// - `ngui_destroy_control_look(look)` destroys it.
/// - `ngui_look_plugin_build_key()` gives look_plugin_build_key() as the
///   plugin was built.
///
/// A plugin links libngui statically and so has its own copy of the code
/// it uses. It must draw only through the DrawContext it is given (its
/// Canvas, Palette and TextSystem), as rule L3 asks of every look: the
/// toolkit's global objects (TextSystem::get_default(), Palette::light(),
/// images of gfx::Bitmap) are other ones in the plugin.
///
/// The look's destructor must not use objects with static storage duration of
/// the plugin: a look that is still registered when the program ends is
/// destroyed after them.
// A macro: it defines the plugin's exported C functions in the plugin.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define LIBNGUI_LOOK_PLUGIN(create)                                          \
  LIBNGUI_LOOK_PLUGIN_EXPORT ::ngui::look::ControlLook*                      \
  ngui_create_control_look(std::uint32_t interface_version) {                \
    if (interface_version != ::ngui::look::ControlLook::interface_version) { \
      return nullptr;                                                        \
    }                                                                        \
    try {                                                                    \
      return (create)();                                                     \
    } catch (...) {                                                          \
      return nullptr;                                                        \
    }                                                                        \
  }                                                                          \
  LIBNGUI_LOOK_PLUGIN_EXPORT void ngui_destroy_control_look(                 \
      ::ngui::look::ControlLook* look) {                                     \
    const std::unique_ptr<::ngui::look::ControlLook> owned(look);            \
  }                                                                          \
  LIBNGUI_LOOK_PLUGIN_EXPORT const char* ngui_look_plugin_build_key() {      \
    static const std::string key =                                           \
        ::ngui::look::extension::look_plugin_build_key();                    \
    return key.c_str();                                                      \
  }
// NOLINTEND(cppcoreguidelines-macro-usage)
