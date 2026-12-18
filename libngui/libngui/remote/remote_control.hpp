/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Remote control: scripting messages from another process of the same
/// user.

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

/// Remote control (specification 20.7, module M26): scripting messages from
/// another process of the same user, over a local socket.
///
/// **Rule T4:** an application listens only after it is told to,
/// Application::enable_remote_control() or the environment variable
/// NGUI_REMOTE_CONTROL=1. The socket is a Unix domain socket (AF_UNIX, on
/// Windows since Windows 10 1803) in a directory of the user's own
/// (default_directory()): never reachable over the network, and only by the
/// user the application runs as (directory 0700, socket 0600, and on Linux and
/// macOS the peer's user id is checked). Each connection also proves itself
/// with a token (specification 24.14): a random one per start of listening, in
/// a file only the user may read (token_path()).
///
/// The protocol: a request is a frame, a little-endian uint32 length and a
/// flattened Message; the application answers each with a frame of the reply.
/// The first request is remote_hello with the token, answered remote_welcome; a
/// connection that begins otherwise, or with another token, is closed without
/// an answer. Client::connect() does that. Then only scripting messages are
/// taken (msg_get_property, msg_set_property, msg_create_property,
/// msg_delete_property, msg_count_properties, msg_execute_property,
/// msg_get_supported_suites); anything else is answered
/// msg_message_not_understood.
namespace ngui::remote {

/// The directory of the sockets of the user's applications: on Linux
/// $XDG_RUNTIME_DIR/ngui, otherwise /tmp/ngui-\<uid\>; on Windows
/// %LOCALAPPDATA%\\ngui\\remote. Made with mode 0700 if missing; refused
/// (invalid_argument) if it exists but is not the user's own and private.
/// \return The directory; ErrorCode::invalid_argument if it is not private to
/// the user, ErrorCode::io_error if it cannot be made, on Windows
/// ErrorCode::not_found without %LOCALAPPDATA%.
[[nodiscard]] LIBNGUI_EXPORT std::expected<std::filesystem::path, Error>
default_directory();

/// The first request on a connection: its string "token" is the application's,
/// read from token_path().
inline constexpr std::uint32_t remote_hello = four_char_code("_RHL");

/// The answer to a remote_hello with the right token.
inline constexpr std::uint32_t remote_welcome = four_char_code("_RWL");

/// The token file of the socket \a socket: its name with ".token" for ".sock".
/// It holds 64 hexadecimal digits, made anew each time the application starts
/// listening, and only the user may read it (mode 0600; on Windows an access
/// list with only the user, not inherited). It goes with the socket.
/// \param socket The path of an application's socket, ending in ".sock".
/// \return The path of its token file, beside the socket.
LIBNGUI_EXPORT
std::filesystem::path token_path(const std::filesystem::path& socket);

/// A running application that has remote control enabled.
struct LIBNGUI_EXPORT Endpoint {
  std::string signature;       ///< Its signature, as in its socket's name.
  std::int64_t process;        ///< Its process id.
  std::filesystem::path path;  ///< Its socket.
};

/// The socket of the application \a signature in process \a process in
/// \a directory: "ngui-\<signature, / as _\>-\<process\>.sock".
/// \param directory The socket directory, such as default_directory().
/// \param signature The application's MIME signature.
/// \param process The application's process id.
/// \return The path of the socket; whether it exists is not checked.
LIBNGUI_EXPORT
std::filesystem::path endpoint_path(const std::filesystem::path& directory,
                                    std::string_view signature,
                                    std::int64_t process);

/// The applications with remote control in \a directory (default_directory() if
/// empty) whose processes still run, in order of their paths.
/// \param directory The socket directory; empty for default_directory().
/// \return The running applications; empty if there are none or the
/// directory cannot be read.
LIBNGUI_EXPORT
std::vector<Endpoint> list_applications(
    const std::filesystem::path& directory = {});

/// A connection to an application's remote control.
class LIBNGUI_EXPORT Client {
 public:
  ~Client();
  /// Takes the connection.
  /// \param other The client to take the connection from.
  Client(Client&& other) noexcept;
  /// Takes the connection.
  /// \param other The client to take the connection from.
  /// \return This client.
  Client& operator=(Client&& other) noexcept;
  /// Not copyable.
  Client(const Client&) = delete;
  /// Not copyable.
  Client& operator=(const Client&) = delete;

  /// Connects to the socket \a path and sends the token of its token_path();
  /// not_found if no application listens there or the token file is missing,
  /// invalid_argument if the application refuses the token, timed_out if it
  /// takes no connection or does not answer within \a timeout (all of it within
  /// that).
  /// \param path The application's socket, such as Endpoint::path.
  /// \param timeout The time for connecting and the welcome together;
  /// ngui::infinite_timeout for no limit (NewGUI: milliseconds, negative for
  /// no limit before; API consistency finding 61). Not negative.
  /// \return The connected client; ErrorCode::not_found,
  /// ErrorCode::invalid_argument or ErrorCode::timed_out as above,
  /// ErrorCode::bad_data if the application answers with something else
  /// than remote_welcome, ErrorCode::io_error if the socket fails.
  [[nodiscard]] static std::expected<Client, Error> connect(
      const std::filesystem::path& path,
      Clock::Time timeout = std::chrono::seconds(10));
  /// Sends \a message and waits for the reply; timed_out after \a timeout,
  /// not_found if the application went away. After any
  /// error the connection is closed, since a late reply could otherwise be
  /// taken for the next one's: each later send() is not_found, connect() again.
  /// \param message The scripting message to send.
  /// \param timeout The time to wait for the reply; ngui::infinite_timeout for
  /// no limit. Not negative.
  /// \return The application's reply; ErrorCode::timed_out or
  /// ErrorCode::not_found as above.
  [[nodiscard]] std::expected<Message, Error> send(
      const Message& message, Clock::Time timeout = std::chrono::seconds(10));

 private:
  Client();

  struct Data;
  std::unique_ptr<Data> data_;
};

}  // namespace ngui::remote
