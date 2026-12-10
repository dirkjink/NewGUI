/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A local stream socket (AF_UNIX: Unix domain sockets, on Windows since
// Windows 10 1803) for remote control (specification 20.7, rule T4), and
// the frames of the protocol: a little-endian uint32 length, then a
// flattened BMessage.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/message.hpp>

namespace ngui::remote::detail {

#ifdef _WIN32
using NativeSocket = std::uintptr_t;
#else
using NativeSocket = int;
#endif

// The largest frame read: a scripting message is small, and a client must
// not make the application allocate what it likes.
inline constexpr std::uint32_t kMaxFrameSize = 16u * 1024 * 1024;

// The largest first frame of a connection (kRemoteHello with the token):
// before it proves itself, a peer must not make the application allocate
// more than a hello needs.
inline constexpr std::uint32_t kMaxHelloSize = 64u * 1024;

// The time \a timeout from now: now for a negative one, never (the
// clock's last time) for one beyond the clock's range.
std::chrono::steady_clock::time_point DeadlineAfter(
    std::chrono::milliseconds timeout);

// What is left until \a deadline, rounded up to whole milliseconds; zero
// once it has passed.
std::chrono::milliseconds Left(std::chrono::steady_clock::time_point deadline);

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
  static std::expected<Socket, Error> Listen(const std::filesystem::path& path);
  // A connection to the socket at \a path; NotFound if no one listens
  // there, TimedOut if it takes no connection within \a timeout (a
  // negative one is none).
  static std::expected<Socket, Error> Connect(
      const std::filesystem::path& path, std::chrono::milliseconds timeout);

  bool IsValid() const;
  void Close();

  // A connection, or nullopt if none came within \a timeout.
  std::expected<std::optional<Socket>, Error> Accept(
      std::chrono::milliseconds timeout);
  // Whether the other end runs as the same user (SO_PEERCRED,
  // getpeereid()); true where the platform cannot tell (Windows: the
  // socket's directory in the user's profile keeps others out).
  bool PeerIsSameUser() const;

  // Writes all of \a bytes; TimedOut unless the other end took all of
  // them within \a timeout (in all, not for each piece), or as soon as
  // \a stop becomes true.
  std::expected<void, Error> WriteAll(std::span<const std::byte> bytes,
                                      std::chrono::milliseconds timeout,
                                      const std::atomic<bool>* stop = nullptr);
  // Reads exactly \a bytes.size() bytes; TimedOut unless all of them came
  // within \a timeout (in all, not for each piece), NotFound if the other
  // end closed, TimedOut as well if \a stop becomes true.
  std::expected<void, Error> ReadExact(std::span<std::byte> bytes,
                                       std::chrono::milliseconds timeout,
                                       const std::atomic<bool>* stop = nullptr);

 private:
  NativeSocket fNative;
};

// \a message as a frame.
std::expected<std::vector<std::byte>, Error> EncodeFrame(
    const BMessage& message);

// The message of the frame \a frame (length and payload): BadData if the
// length does not match or is too large, or the payload is no message.
std::expected<BMessage, Error> DecodeFrame(std::span<const std::byte> frame);

std::expected<void, Error> WriteFrame(Socket& socket, const BMessage& message,
                                      std::chrono::milliseconds timeout,
                                      const std::atomic<bool>* stop = nullptr);
// The next frame's message, all of it within \a timeout: BadData if its
// length is larger than \a limit (nothing more is read then) or the
// payload is no message.
std::expected<BMessage, Error> ReadFrame(
    Socket& socket, std::chrono::milliseconds timeout,
    const std::atomic<bool>* stop = nullptr,
    std::uint32_t limit = kMaxFrameSize);

}  // namespace ngui::remote::detail
