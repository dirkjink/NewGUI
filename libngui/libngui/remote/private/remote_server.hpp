/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The application's side of remote control (specification 20.7): a thread
// that accepts connections on the socket and passes their scripting
// messages to the application.

#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/remote_services.hpp>
#include <libngui/remote/private/local_socket.hpp>

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

namespace ngui::remote::details {

// Whether \a what is a scripting command remote control passes on.
bool is_remote_command(std::uint32_t what);

// A new token: 64 hexadecimal digits from the system's random source.
[[nodiscard]] std::expected<std::string, Error> new_token();

// Makes the token file \a path (replacing an old one) readable by the user
// only: mode 0600, on Windows an access list with only the user.
[[nodiscard]] std::expected<void, Error> write_token(
    const std::filesystem::path& path, std::string_view token);

// The token in \a path; not_found without the file, bad_data unless it holds
// exactly a token's 64 characters.
[[nodiscard]] std::expected<std::string, Error> read_token(
    const std::filesystem::path& path);

class RemoteServer final : public ngui::details::RemoteListener {
 public:
  // Listens at \a path and passes requests to \a application.
  [[nodiscard]] static std::expected<std::unique_ptr<RemoteServer>, Error>
  start(const std::filesystem::path& path, const Messenger& application);
  // Stops the thread and removes the socket and its token file.
  ~RemoteServer() override;
  RemoteServer(const RemoteServer&) = delete;
  RemoteServer& operator=(const RemoteServer&) = delete;
  RemoteServer(RemoteServer&&) = delete;
  RemoteServer& operator=(RemoteServer&&) = delete;

  [[nodiscard]] const std::filesystem::path& path() const override;

 private:
  RemoteServer(std::filesystem::path path, std::string token, Socket listener,
               Messenger application);
  void run();
  bool welcome(Socket& connection);
  void serve(Socket& connection);
  [[nodiscard]] std::expected<Message, Error> ask_application(Message request);

  std::filesystem::path path_;
  std::string token_;
  Socket listener_;
  Messenger application_;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

}  // namespace ngui::remote::details
