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
#include <libngui/export_remote.hpp>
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
/// Windows since Windows 10 1803), never reachable over the network. What keeps
/// other users of the machine out differs by system and by directory:
/// - **The token**, on every system and in every directory: each connection
///   proves itself with a token (specification 24.14), a random one per start
///   of listening, in a file only the user may read (token_path()). It is the
///   one protection that does not depend on where the socket lies; ADR-083
///   derives it.
/// - **The directory**, for default_directory() on every system but Windows:
///   it has mode 0700 and is refused unless it is the user's own and closed to
///   everyone else. On Windows default_directory() lies in the user's profile
///   and is not inspected. A directory passed to
///   Application::enable_remote_control() is inspected on no system:
///   protecting it is the caller's part.
/// - **The socket's mode** 0600, on every system but Windows, which sets none.
/// - **The peer's user id**, checked on Linux, macOS and FreeBSD; elsewhere
///   every peer that reaches the socket passes.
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
///
/// Who has the token is trusted: remote control drives the whole application,
/// and may end it. The limits below keep a mistake or a client that hangs from
/// blocking the application; they are no protection against a hostile holder
/// of the token. In particular a frame of 16 MiB made of very small items takes
/// a multiple of its size in memory while it is a Message.
///
/// The limits a client meets:
/// - **One connection at a time:** remote control is a person's tool or a
///   test's, not a server for many. While one client is connected, the
///   Client::connect() of another waits and ends ErrorCode::timed_out unless
///   the first one goes in time. When more wait than the system queues (about
///   four), a further one ends ErrorCode::not_found at once except on Linux.
/// - **60 seconds of silence:** the application closes a connection on which
///   no request came for that long. The next Client::send() fails then
///   (ErrorCode::not_found or ErrorCode::io_error); connect again.
/// - **16 MiB a frame:** Client::send() refuses a message that is larger when
///   flattened (ErrorCode::invalid_argument) before anything is sent. A reply
///   that would be larger is not sent: the application closes the connection,
///   and the client's send() ends ErrorCode::not_found. (ErrorCode::bad_data
///   for a larger frame comes only from a peer that is not NewGUI's.) The
///   first request, remote_hello, may have 64 KiB.
/// - **10 seconds for the application to answer** a request, counted from when
///   the application has read it; after that the reply is
///   msg_message_not_understood with the error of a timeout. That reply comes
///   after the 10 s a client waits by default, which have run since before the
///   request was written: a client that wants it passes Client::send() a
///   longer timeout.
namespace ngui::remote {

/// The directory of the sockets of the user's applications. On Windows
/// %LOCALAPPDATA%\\ngui\\remote; on every other system $XDG_RUNTIME_DIR/ngui
/// if that variable is set and not empty, otherwise /tmp/ngui-\<uid\>. Made if
/// missing.
///
/// On every system but Windows it is made with mode 0700, and refused
/// (invalid_argument) if it exists but is not a directory of the user's own
/// that is closed to group and others; a symbolic link is refused as well. On
/// Windows it gets what the user's profile grants and is not inspected, so
/// invalid_argument does not occur there.
/// \return The directory; ErrorCode::invalid_argument, on every system but
/// Windows, if it is not private to the user; ErrorCode::io_error if it cannot
/// be made; on Windows ErrorCode::not_found without %LOCALAPPDATA%.
[[nodiscard]] LIBNGUI_REMOTE_EXPORT std::expected<std::filesystem::path, Error>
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
[[nodiscard]] LIBNGUI_REMOTE_EXPORT std::filesystem::path token_path(
    const std::filesystem::path& socket);

/// A running application that has remote control enabled.
struct Endpoint {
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
[[nodiscard]] LIBNGUI_REMOTE_EXPORT std::filesystem::path endpoint_path(
    const std::filesystem::path& directory, std::string_view signature,
    std::int64_t process);

/// The applications with remote control in \a directory (default_directory() if
/// empty) whose processes still run, in order of their paths.
/// \param directory The socket directory; empty for default_directory().
/// \return The running applications; empty if there are none or the
/// directory cannot be read.
[[nodiscard]] LIBNGUI_REMOTE_EXPORT std::vector<Endpoint> list_applications(
    const std::filesystem::path& directory = {});

/// A connection to an application's remote control.
class LIBNGUI_REMOTE_EXPORT Client {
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
  /// invalid_argument if the application closes the connection without an
  /// answer (a wrong token, among others), timed_out if it
  /// takes no connection or does not answer within \a timeout (all of it within
  /// that). The application serves one connection at a time: while another
  /// client is connected, this one waits for it to go and is timed_out if it
  /// does not.
  /// \param path The application's socket, such as Endpoint::path.
  /// \param timeout The time for connecting and the welcome together;
  /// ngui::infinite_timeout for no limit. Not negative.
  /// \return The connected client. Otherwise:
  /// - ErrorCode::not_found: the token file is missing, or no application
  ///   listens at \a path;
  /// - ErrorCode::invalid_argument: the application closed the connection
  ///   without an answer, as it does for a wrong token, but also for a peer of
  ///   another user, a hello that is not complete within 5 seconds and when it
  ///   stops listening meanwhile; or \a path is too long for a socket address
  ///   (about 100 bytes). An empty \a path is ErrorCode::not_found, since its
  ///   token file is looked for first;
  /// - ErrorCode::timed_out: the application took no connection or did not
  ///   answer within \a timeout, as when it serves another client;
  /// - ErrorCode::bad_data: the token file does not hold exactly a token, or
  ///   the application answered with something else than remote_welcome;
  /// - ErrorCode::io_error: the token file cannot be read, or the socket fails.
  [[nodiscard]] static std::expected<Client, Error> connect(
      const std::filesystem::path& path,
      Clock::Time timeout = std::chrono::seconds(10));
  /// Sends \a message and waits for the reply; timed_out after \a timeout,
  /// not_found if the application went away or closed the connection, which it
  /// does after 60 seconds without a request. After any
  /// error the connection is closed, since a late reply could otherwise be
  /// taken for the next one's: each later send() is not_found, connect() again.
  /// \param message The scripting message to send; flattened, at most 16 MiB.
  /// \param timeout The time to wait for the reply, from before the request is
  /// written; ngui::infinite_timeout for no limit. Not negative. The reply
  /// for an application that does not answer comes after its own 10 seconds,
  /// so it needs more than the default; with the default the result is
  /// ErrorCode::timed_out.
  /// \return The application's reply: for a request it did not take
  /// (no scripting message, no answer of the application within 10 seconds)
  /// that is msg_message_not_understood. Otherwise:
  /// - ErrorCode::timed_out: the request could not be sent or no reply came
  ///   within \a timeout;
  /// - ErrorCode::not_found: not connected (an earlier error closed the
  ///   connection), or the application went away or closed the connection,
  ///   as it does for a reply larger than 16 MiB, which it cannot send;
  /// - ErrorCode::invalid_argument: \a message is larger than 16 MiB when
  ///   flattened; nothing was sent;
  /// - ErrorCode::bad_data: the reply is no message, or a frame larger than
  ///   16 MiB, which only a peer that is not NewGUI's sends;
  /// - ErrorCode::io_error: the socket failed;
  /// - the errors of Message::flatten() (ErrorCode::not_supported for a
  ///   pointer or messenger field, ErrorCode::out_of_range beyond its counts);
  ///   nothing was sent.
  /// Each of them closes the connection.
  [[nodiscard]] std::expected<Message, Error> send(
      const Message& message, Clock::Time timeout = std::chrono::seconds(10));

 private:
  Client();

  struct Data;
  std::unique_ptr<Data> data_;
};

}  // namespace ngui::remote
