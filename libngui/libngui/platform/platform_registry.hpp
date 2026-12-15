/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief PlatformRegistry: the window systems a program can run on.

#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform {

/// The window systems a program can run on, by name (module P1,
///  specification 20.2): "headless" is always there;
/// SdlPlatform::add_to_registry() adds "sdl3". Application::use_platform(name)
/// creates one from get_default(). A platform with a negative priority is only
/// created by its name ("headless": a program without a display must not run
/// unseen). Thread-safe.
class LIBNGUI_EXPORT PlatformRegistry {
 public:
  /// Creates a new platform; an error if it cannot (no display ...).
  using Factory = std::function<
      std::expected<std::unique_ptr<extension::Platform>, Error>()>;

  /// An empty registry; normally get_default() is used.
  PlatformRegistry() = default;
  /// Not copyable.
  PlatformRegistry(const PlatformRegistry&) = delete;
  /// Not copyable.
  PlatformRegistry& operator=(const PlatformRegistry&) = delete;
  PlatformRegistry(PlatformRegistry&&) = delete;
  PlatformRegistry& operator=(PlatformRegistry&&) = delete;
  ~PlatformRegistry() = default;

  /// The registry of the process, with "headless" at priority -1.
  static PlatformRegistry& get_default();

  /// Adds a platform; false if \a name is taken or empty or \a factory is
  /// empty.
  bool add(std::string name, int priority, Factory factory);
  /// The registered names, highest priority first.
  std::vector<std::string> names() const;
  /// A new platform \a name; not_found if there is none, else its factory's
  /// result.
  std::expected<std::unique_ptr<extension::Platform>, Error> create(
      std::string_view name) const;
  /// The platform \a preferred, else the one the environment variable
  /// NGUI_PLATFORM names (tests run with "headless"), else the first of
  /// priority 0 or more that can be created. not_found (with the last error) if
  /// none can.
  std::expected<std::unique_ptr<extension::Platform>, Error> create_preferred(
      std::string_view preferred = {}) const;

 private:
  struct LIBNGUI_EXPORT Entry {
    std::string name;
    int priority;
    Factory factory;
  };

  mutable std::mutex lock_;
  std::vector<Entry> entries_;
};

}  // namespace ngui::platform
