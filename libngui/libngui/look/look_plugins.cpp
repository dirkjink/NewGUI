/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Looks as plugins (specification 18.6, module M17c): a shared library made
// with LIBNGUI_LOOK_PLUGIN(), loaded with dlopen() or LoadLibrary(), checked
// (build key, interface version, L12) and registered; it stays loaded while
// its look lives.

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/extension/look_plugin.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/private/foundation/function_symbol.hpp>
#include <libngui/private/foundation/utf8_path.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if LIBNGUI_IS(OS_WINDOWS)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

namespace ngui::look {

namespace {

using CreateFunction = ControlLook* (*)(std::uint32_t);
using DestroyFunction = void (*)(ControlLook*);
using BuildKeyFunction = const char* (*)();

// The file name extensions of plugins; on macOS also CMake's for MODULE
// libraries.
#if LIBNGUI_IS(OS_WINDOWS)
constexpr std::array<std::string_view, 1> library_extensions = {".dll"};
#elif LIBNGUI_IS(OS_MACOS)
constexpr std::array<std::string_view, 2> library_extensions = {".dylib",
                                                                ".so"};
#else
constexpr std::array<std::string_view, 1> library_extensions = {".so"};
#endif

// A loaded shared library, unloaded when the last reference goes.
class PluginLibrary {
 public:
  static std::expected<std::shared_ptr<PluginLibrary>, Error> open(
      const std::filesystem::path& file) {
#if LIBNGUI_IS(OS_WINDOWS)
    // only the plugin's own directory and the system's, not the current
    // one or PATH, for the libraries it depends on; that needs an
    // absolute path with backslashes
    std::error_code error;
    std::filesystem::path full = std::filesystem::absolute(file, error);
    if (error) {
      full = file;
    }
    full.make_preferred();
    HMODULE handle = ::LoadLibraryExW(
        full.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (handle == nullptr) {
      return failure(ErrorCode::io_error,
                     "cannot load " + ngui::details::utf8_from_path(file) +
                         " (error " + std::to_string(::GetLastError()) + ")");
    }
#else
    void* handle = ::dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
      const char* reason = ::dlerror();
      return failure(ErrorCode::io_error,
                     "cannot load " + ngui::details::utf8_from_path(file) +
                         ": " + (reason != nullptr ? reason : "unknown error"));
    }
#endif
    return std::shared_ptr<PluginLibrary>(new PluginLibrary(handle));
  }

  PluginLibrary(const PluginLibrary&) = delete;
  PluginLibrary& operator=(const PluginLibrary&) = delete;

  ~PluginLibrary() {
#if LIBNGUI_IS(OS_WINDOWS)
    ::FreeLibrary(static_cast<HMODULE>(handle_));
#else
    ::dlclose(handle_);
#endif
  }
  PluginLibrary(PluginLibrary&&) = delete;
  PluginLibrary& operator=(PluginLibrary&&) = delete;

  // The function \a name exports, or nullptr.
  template <typename Function>
  Function symbol(const char* name) const {
#if LIBNGUI_IS(OS_WINDOWS)
    // over void (*)(), the generic function pointer, which casts to any
    // other without -Wcast-function-type
    const FARPROC symbol =
        ::GetProcAddress(static_cast<HMODULE>(handle_), name);
    return ngui::details::function_from_symbol<Function>(
        ngui::details::function_from_symbol<void (*)()>(symbol));
#else
    return ngui::details::function_from_symbol<Function>(
        ::dlsym(handle_, name));
#endif
  }

 private:
  explicit PluginLibrary(void* handle) : handle_(handle) {}

  void* handle_;
};

}  // namespace

std::expected<std::string, Error> LookRegistry::load_plugin(
    const std::filesystem::path& file) {
  auto library = PluginLibrary::open(file);
  if (!library.has_value()) {
    return std::unexpected(library.error());
  }

  const auto create =
      (*library)->symbol<CreateFunction>("ngui_create_control_look");
  const auto destroy =
      (*library)->symbol<DestroyFunction>("ngui_destroy_control_look");
  const auto build_key =
      (*library)->symbol<BuildKeyFunction>("ngui_look_plugin_build_key");
  if (create == nullptr || destroy == nullptr || build_key == nullptr) {
    return failure(ErrorCode::invalid_argument,
                   ngui::details::utf8_from_path(file) +
                       " is no look plugin (LIBNGUI_LOOK_PLUGIN())");
  }

  const char* theirs = build_key();
  const std::string ours = extension::look_plugin_build_key();
  if (theirs == nullptr || ours != theirs) {
    return failure(ErrorCode::not_supported,
                   ngui::details::utf8_from_path(file) + " was built for \"" +
                       (theirs != nullptr ? theirs : "") +
                       "\", this program is \"" + ours + "\"");
  }

  ControlLook* made = create(ControlLook::interface_version);
  if (made == nullptr) {
    return failure(ErrorCode::not_supported,
                   ngui::details::utf8_from_path(file) +
                       " declines the look interface version " +
                       std::to_string(ControlLook::interface_version) +
                       " (L12)");
  }
  // The look keeps its library loaded: the deleter holds it and drops it
  // only after the plugin destroyed the look.
  const std::shared_ptr<const ControlLook> look(
      made, [library = *library, destroy, made](const ControlLook* /*gone*/) {
        destroy(made);
      });

  std::string id(look->info().id);
  // Each call returns the same look.
  // NOLINTNEXTLINE(performance-no-automatic-move)
  if (auto added = add(id, [look] { return look; }); !added.has_value()) {
    return failure(
        added.error().code,
        ngui::details::utf8_from_path(file) + ": " +
            (id.empty() ? "an empty look id" : added.error().message));
  }
  return id;
}

LookPluginReport LookRegistry::load_plugins(
    const std::filesystem::path& directory) {
  LookPluginReport report;
  std::error_code error;
  std::vector<std::filesystem::path> files;
  for (std::filesystem::directory_iterator entry(directory, error), end;
       !error && entry != end; entry.increment(error)) {
    if (entry->is_regular_file(error) &&
        std::ranges::find(library_extensions, entry->path().extension()) !=
            library_extensions.end()) {
      files.push_back(entry->path());
    }
  }
  if (error) {
    report.warnings.push_back("cannot read the look plugins in " +
                              ngui::details::utf8_from_path(directory) + ": " +
                              error.message());
  }

  std::ranges::sort(files);
  for (const std::filesystem::path& file : files) {
    if (auto id = load_plugin(file)) {
      report.ids.push_back(std::move(*id));
    } else {
      report.warnings.push_back(id.error().message);
    }
  }
  return report;
}

}  // namespace ngui::look
