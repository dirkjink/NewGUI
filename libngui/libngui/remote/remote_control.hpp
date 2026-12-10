/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>

/*! Remote control (specification 20.7, module M26): scripting messages from
    another process of the same user, over a local socket.

    **Rule T4:** an application listens only after it is told to,
    BApplication::EnableRemoteControl() or the environment variable
    NGUI_REMOTE_CONTROL=1. The socket is a Unix domain socket (AF_UNIX, on
    Windows since Windows 10 1803) in a directory of the user's own
    (DefaultDirectory()): never reachable over the network, and only by the
    user the application runs as (directory 0700, socket 0600, and on Linux
    and macOS the peer's user id is checked). Each connection also proves
    itself with a token (specification 24.14): a random one per start of
    listening, in a file only the user may read (TokenPath()).

    The protocol: a request is a frame, a little-endian uint32 length and a
    flattened BMessage; the application answers each with a frame of the
    reply. The first request is kRemoteHello with the token, answered
    kRemoteWelcome; a connection that begins otherwise, or with another
    token, is closed without an answer. Client::Connect() does that. Then
    only scripting messages are taken (kGetProperty, kSetProperty,
    kCreateProperty, kDeleteProperty, kCountProperties, kExecuteProperty,
    kGetSupportedSuites); anything else is answered kMessageNotUnderstood.
*/
namespace ngui::remote {

/*! The directory of the sockets of the user's applications: on Linux
    $XDG_RUNTIME_DIR/ngui, otherwise /tmp/ngui-\<uid\>; on Windows
    %LOCALAPPDATA%\\ngui\\remote. Made with mode 0700 if missing; refused
    (InvalidArgument) if it exists but is not the user's own and private. */
NGUI_EXPORT
std::expected<std::filesystem::path, Error> DefaultDirectory();

/*! The first request on a connection: its string "token" is the
    application's, read from TokenPath(). */
inline constexpr std::uint32_t kRemoteHello = FourCharCode("_RHL");

/*! The answer to a kRemoteHello with the right token. */
inline constexpr std::uint32_t kRemoteWelcome = FourCharCode("_RWL");

/*! The token file of the socket \a socket: its name with ".token" for
    ".sock". It holds 64 hexadecimal digits, made anew each time the
    application starts listening, and only the user may read it (mode 0600;
    on Windows an access list with only the user, not inherited). It goes
    with the socket. */
NGUI_EXPORT
std::filesystem::path TokenPath(const std::filesystem::path& socket);

/*! A running application that has remote control enabled. */
struct NGUI_EXPORT Endpoint {
  std::string signature;      /*!< Its signature, as in its socket's name. */
  std::int64_t process;       /*!< Its process id. */
  std::filesystem::path path; /*!< Its socket. */
};

/*! The socket of the application \a signature in process \a process in
    \a directory: "ngui-\<signature, / as _\>-\<process\>.sock". */
NGUI_EXPORT
std::filesystem::path EndpointPath(const std::filesystem::path& directory,
                                   std::string_view signature,
                                   std::int64_t process);

/*! The applications with remote control in \a directory (DefaultDirectory()
    if empty) whose processes still run, in order of their paths. */
NGUI_EXPORT
std::vector<Endpoint> ListApplications(
    const std::filesystem::path& directory = {});

/*! A connection to an application's remote control. */
class NGUI_EXPORT Client {
 public:
  ~Client();
  Client(Client&& other) noexcept;
  /*!< Takes the connection. */
  Client& operator=(Client&& other) noexcept;
  /*!< Takes the connection. */

  static std::expected<Client, Error> Connect(
      const std::filesystem::path& path,
      std::chrono::milliseconds timeout = std::chrono::seconds(10));
  /*!< Connects to the socket \a path and sends the token
       of its TokenPath(); NotFound if no application listens
       there or the token file is missing, InvalidArgument if
       the application refuses the token, TimedOut if it takes
       no connection or does not answer within \a timeout
       (all of it within that; a negative one is none). */
  std::expected<BMessage, Error> Send(
      const BMessage& message,
      std::chrono::milliseconds timeout = std::chrono::seconds(10));
  /*!< Sends \a message and waits for the reply; TimedOut
       after \a timeout (a negative one is none), NotFound if
       the application went away. After any error the
       connection is closed, since a late reply could
       otherwise be taken for the next one's: each later
       Send() is NotFound, Connect() again. */

 private:
  Client();

  struct Data;
  std::unique_ptr<Data> fData;
};

}  // namespace ngui::remote
