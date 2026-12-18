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

/// The window systems a program can run on, by name (module P1, specification
/// 20.2): "headless" is always there; SdlPlatform::add_to_registry() adds
/// "sdl3". Application::use_platform(name) creates one from get_default(). A
/// platform with a negative priority is only created by its name ("headless": a
/// program without a display must not run unseen). Thread-safe.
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
  /// \return The registry of the process, made at the first call and never
  /// destroyed.
  static PlatformRegistry& get_default();

  /// Adds a platform.
  /// \param name The platform's name, as create() takes it; not empty and not
  /// taken.
  /// \param priority Its rank for create_preferred(), highest first; negative
  /// to create it only by its name.
  /// \param factory Creates the platform; not empty.
  /// \return Nothing if it was added; ErrorCode::invalid_argument if \a name
  /// or \a factory is empty, ErrorCode::already_exists if \a name is taken
  /// (NewGUI: false before, API consistency finding 56).
  [[nodiscard]] std::expected<void, Error> add(std::string name, int priority,
                                               Factory factory);
  /// The registered names, highest priority first.
  /// \return The registered names, highest priority first; among equal
  /// priorities in the order they were added.
  std::vector<std::string> names() const;
  /// A new platform \a name; not_found if there is none, else its factory's
  /// result.
  /// \param name The platform's name.
  /// \return The new platform; ErrorCode::not_found if no platform \a name is
  /// registered, else the error of its factory.
  [[nodiscard]] std::expected<std::unique_ptr<extension::Platform>, Error>
  create(std::string_view name) const;
  /// The platform \a preferred, else the one the environment variable
  /// NGUI_PLATFORM names (tests run with "headless"), else the first of
  /// priority 0 or more that can be created. not_found (with the last error) if
  /// none can.
  /// \param preferred The name of the platform wanted; empty to choose as
  /// described.
  /// \return The new platform; for a name given or set in NGUI_PLATFORM the
  /// result of create(), otherwise ErrorCode::not_found, with the last
  /// factory's error message, if none can be created.
  [[nodiscard]] std::expected<std::unique_ptr<extension::Platform>, Error>
  create_preferred(std::string_view preferred = {}) const;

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
