/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief BackendRegistry: the drawing backends a program can choose from.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>

#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::gfx {

/// The backends a program can choose from (specification 12, M11): each
/// registered with a name and a priority. The default registry always has
/// "dump" (DumpBackend) with priority 0; Skia and Blend2D register themselves
/// with higher priorities when they are built in.
class LIBNGUI_EXPORT BackendRegistry {
 public:
  /// Creates a new backend.
  using Factory = std::function<std::unique_ptr<extension::Backend>()>;

  /// An empty registry; normally get_default() is used.
  BackendRegistry() = default;

  /// Not copyable.
  BackendRegistry(const BackendRegistry&) = delete;
  /// Not copyable.
  BackendRegistry& operator=(const BackendRegistry&) = delete;
  BackendRegistry(BackendRegistry&&) = delete;
  BackendRegistry& operator=(BackendRegistry&&) = delete;
  ~BackendRegistry() = default;

  /// The registry of the process, with "dump".
  /// \return The process-wide registry; it is never destroyed and has "dump"
  /// with priority 0 from the start.
  [[nodiscard]] static BackendRegistry& get_default();

  /// Adds a backend.
  /// \param name The name to register the backend under, e.g. "skia"; must not
  /// be empty or taken.
  /// \param priority Its rank: create_preferred() picks the highest priority
  /// when nothing else is asked for; equal priorities keep the order of
  /// registration.
  /// \param factory Creates a new backend for create(); must not be empty. It
  /// runs outside the registry's lock and may return nullptr if the backend
  /// cannot start.
  /// \return Nothing if the backend was added; ErrorCode::invalid_argument if
  /// \a name or \a factory is empty, ErrorCode::already_exists if \a name is
  /// taken (NewGUI: false before, API consistency finding 56).
  [[nodiscard]] std::expected<void, Error> add(std::string name, int priority,
                                               Factory factory);
  /// The registered names, highest priority first.
  /// \return A copy of the registered names, highest priority first; equal
  /// priorities in the order of registration.
  [[nodiscard]] std::vector<std::string> names() const;

  /// A new backend \a name; ErrorCode::not_found if there is none,
  /// ErrorCode::not_supported if its factory fails.
  /// \param name The registered name of the backend.
  /// \return The new backend, owned by the caller; ErrorCode::not_found if no
  /// backend is registered as \a name, ErrorCode::not_supported if its factory
  /// returned nullptr.
  [[nodiscard]] std::expected<std::unique_ptr<extension::Backend>, Error>
  create(std::string_view name) const;
  /// The backend \a preferred (for a setting), else the one the environment
  /// variable NGUI_BACKEND names, else the first that can be made, highest
  /// priority first; as PlatformRegistry::create_preferred().
  /// \param preferred The name of the backend wanted, e.g. from a setting;
  /// empty to fall back to NGUI_BACKEND, then to the priorities.
  /// \return The new backend, owned by the caller; for a name given or set in
  /// NGUI_BACKEND the result of create() (not_found for an unknown name,
  /// not_supported if its factory fails), otherwise ErrorCode::not_found, with
  /// the last factory's error message, if none can be made.
  [[nodiscard]] std::expected<std::unique_ptr<extension::Backend>, Error>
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

}  // namespace ngui::gfx
