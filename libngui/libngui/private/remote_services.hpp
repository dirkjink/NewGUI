/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What Application needs of remote control and recording, which are in the
// optional library ngui::remote (ADR-154): the library installs its services
// (remote::install()), and the core knows only this interface.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/messenger.hpp>

#include <expected>
#include <filesystem>
#include <memory>
#include <string>

namespace ngui::details {

// Remote control that listens; ends with the object.
class RemoteListener {
 public:
  RemoteListener() = default;
  virtual ~RemoteListener() = default;
  RemoteListener(const RemoteListener&) = delete;
  RemoteListener& operator=(const RemoteListener&) = delete;
  RemoteListener(RemoteListener&&) = delete;
  RemoteListener& operator=(RemoteListener&&) = delete;

  // Its socket.
  [[nodiscard]] virtual const std::filesystem::path& path() const = 0;
};

// Its members are called on the application's thread, stop_recording() by the
// application's destructor on any.
class RemoteServices {
 public:
  RemoteServices() = default;
  virtual ~RemoteServices() = default;
  RemoteServices(const RemoteServices&) = delete;
  RemoteServices& operator=(const RemoteServices&) = delete;
  RemoteServices(RemoteServices&&) = delete;
  RemoteServices& operator=(RemoteServices&&) = delete;

  // Listens in \a directory (the default one if empty) for \a application
  // with \a signature, and puts the listener into \a listener. One that is
  // there already goes: before the new one starts if it is at the same path,
  // after that otherwise, so that a failure leaves it.
  [[nodiscard]] virtual std::expected<void, Error> listen(
      std::unique_ptr<RemoteListener>& listener,
      const std::filesystem::path& directory, const std::string& signature,
      const Messenger& application) = 0;

  // Application::start_recording() and stop_recording().
  [[nodiscard]] virtual std::expected<void, Error> start_recording(
      const std::filesystem::path& file, const std::string& signature) = 0;
  [[nodiscard]] virtual std::expected<void, Error> stop_recording() = 0;
};

// The services of the process, nullptr without the library. What was set has
// to live until the process ends.
[[nodiscard]] RemoteServices* remote_services();
LIBNGUI_EXPORT void set_remote_services(RemoteServices* services);

}  // namespace ngui::details
