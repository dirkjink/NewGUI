/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A local stream socket (AF_UNIX: Unix domain sockets, on Windows since
// Windows 10 1803) for remote control (specification 20.7, rule T4), and
// the frames of the protocol: a little-endian uint32 length, then a
// flattened Message.

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace ngui::remote::details {

#if LIBNGUI_IS(OS_WINDOWS)
using NativeSocket = std::uintptr_t;
#else
using NativeSocket = int;
#endif

// The largest frame read: a scripting message is small, and a client must
// not make the application allocate what it likes.
inline constexpr std::uint32_t max_frame_size = 16U * 1024 * 1024;

// The largest first frame of a connection (remote_hello with the token):
// before it proves itself, a peer must not make the application allocate
// more than a hello needs.
inline constexpr std::uint32_t max_hello_size = 64U * 1024;

// The time \a timeout from now: now for a negative one, never (the
// clock's last time) for one beyond the clock's range.
std::chrono::steady_clock::time_point deadline_after(
    std::chrono::milliseconds timeout);

// What is left until \a deadline, rounded up to whole milliseconds; zero
// once it has passed.
std::chrono::milliseconds left(std::chrono::steady_clock::time_point deadline);

class Socket {
 public:
  Socket();
  explicit Socket(NativeSocket native);
  ~Socket();

  Socket(Socket&& other) noexcept;
  Socket& operator=(Socket&& other) noexcept;
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;

  // The sockets are non-blocking: each call below waits at most as long
  // as it is told.

  // A listening socket at \a path, which must not be longer than the
  // platform allows (about 100 bytes); an old file there is removed.
  // Only the user may connect: on POSIX the file gets mode 0600.
  [[nodiscard]] static std::expected<Socket, Error> listen(
      const std::filesystem::path& path);
  // A connection to the socket at \a path; not_found if no one listens
  // there, timed_out if it takes no connection within \a timeout (a
  // negative one is none).
  [[nodiscard]] static std::expected<Socket, Error> connect(
      const std::filesystem::path& path, std::chrono::milliseconds timeout);

  [[nodiscard]] bool is_valid() const;
  void close();

  // A connection, or nullopt if none came within \a timeout.
  [[nodiscard]] std::expected<std::optional<Socket>, Error> accept(
      std::chrono::milliseconds timeout) const;
  // Whether the other end runs as the same user (SO_PEERCRED,
  // getpeereid()); true where the platform cannot tell (Windows and other
  // systems): there the token keeps others out, as the namespace
  // documentation of ngui::remote says, and the socket's directory only
  // when it is default_directory().
  [[nodiscard]] bool peer_is_same_user() const;

  // Writes all of \a bytes; timed_out unless the other end took all of
  // them within \a timeout (in all, not for each piece), or as soon as
  // \a stop becomes true.
  [[nodiscard]] std::expected<void, Error> write_all(
      std::span<const std::byte> bytes, std::chrono::milliseconds timeout,
      const std::atomic<bool>* stop = nullptr) const;
  // Reads exactly \a bytes.size() bytes; timed_out unless all of them came
  // within \a timeout (in all, not for each piece), not_found if the other
  // end closed, timed_out as well if \a stop becomes true.
  [[nodiscard]] std::expected<void, Error> read_exact(
      std::span<std::byte> bytes, std::chrono::milliseconds timeout,
      const std::atomic<bool>* stop = nullptr) const;

 private:
  NativeSocket native_;
};

// \a message as a frame.
[[nodiscard]] std::expected<std::vector<std::byte>, Error> encode_frame(
    const Message& message);

// The message of the frame \a frame (length and payload): bad_data if the
// length does not match or is too large, or the payload is no message.
[[nodiscard]] std::expected<Message, Error> decode_frame(
    std::span<const std::byte> frame);

[[nodiscard]] std::expected<void, Error> write_frame(
    Socket& socket, const Message& message, std::chrono::milliseconds timeout,
    const std::atomic<bool>* stop = nullptr);
// The next frame's message, all of it within \a timeout: bad_data if its
// length is larger than \a limit (nothing more is read then) or the
// payload is no message.
[[nodiscard]] std::expected<Message, Error> read_frame(
    Socket& socket, std::chrono::milliseconds timeout,
    const std::atomic<bool>* stop = nullptr,
    std::uint32_t limit = max_frame_size);

}  // namespace ngui::remote::details
