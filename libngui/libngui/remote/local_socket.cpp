/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/private/local_socket.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <limits>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include <libngui/private/utf8_path.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <afunix.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace ngui::remote::detail {

namespace {

#ifdef _WIN32
const NativeSocket kInvalid = static_cast<NativeSocket>(INVALID_SOCKET);

// Winsock is started once and never stopped: the process may use sockets
// until its end.
bool StartWinsock() {
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return started;
}

SOCKET
Handle(NativeSocket native) { return static_cast<SOCKET>(native); }

std::string LastError() {
  return std::system_category().message(WSAGetLastError());
}
#else
constexpr NativeSocket kInvalid = -1;

std::string LastError() { return std::system_category().message(errno); }
#endif

// Waits are cut into slices of this, so that a stop flag is seen within a
// fifth of a second.
constexpr std::chrono::milliseconds kSlice(200);

// Whether the last call failed only because it would have blocked.
bool WouldBlock() {
#ifdef _WIN32
  return WSAGetLastError() == WSAEWOULDBLOCK;
#else
  const int error = errno;
#if EAGAIN != EWOULDBLOCK
  if (error == EWOULDBLOCK) {
    return true;
  }
#endif
  return error == EAGAIN;
#endif
}

#if defined(_WIN32) || defined(__APPLE__)
// \a native, made non-blocking: every wait is a poll() with a deadline (a
// client that reads nothing must not hold a thread for ever). Linux makes
// the sockets so (SOCK_NONBLOCK).
NativeSocket NonBlocking(NativeSocket native) {
  if (native == kInvalid) {
    return native;
  }
#ifdef _WIN32
  u_long on = 1;
  (void)ioctlsocket(Handle(native), FIONBIO, &on);
#else
  const int flags = fcntl(native, F_GETFL);
  if (flags >= 0) {
    (void)fcntl(native, F_SETFL, flags | O_NONBLOCK);
  }
#endif
  return native;
}
#endif

// The address of \a path; InvalidArgument if it does not fit. UTF-8, which
// is what Windows takes in sun_path ("a Win32 UTF-8 file system path",
// Microsoft's announcement of AF_UNIX), not the code page of path.string();
// elsewhere the path's bytes as they are.
std::expected<sockaddr_un, Error> AddressOf(const std::filesystem::path& path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::string text = ngui::detail::Utf8FromPath(path);
  if (text.empty()) {
    return Failure(ErrorCode::InvalidArgument,
                   "the socket path is empty or no UTF-8");
  }
  if (text.size() >= sizeof(address.sun_path)) {
    return Failure(ErrorCode::InvalidArgument,
                   "the socket path is too long: " + text);
  }
  std::memcpy(address.sun_path, text.c_str(), text.size() + 1);
  return address;
}

#ifdef __APPLE__
// What Linux sets when making a socket: closed on exec, no SIGPIPE when the
// peer is gone (macOS has neither SOCK_CLOEXEC nor MSG_NOSIGNAL), and
// non-blocking.
int Prepared(int native) {
  if (native >= 0) {
    (void)fcntl(native, F_SETFD, FD_CLOEXEC);
    const int on = 1;
    (void)setsockopt(native, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
  }
  return NonBlocking(native);
}
#endif

NativeSocket NewSocket() {
#ifdef _WIN32
  if (!StartWinsock()) {
    return kInvalid;
  }
  return NonBlocking(
      static_cast<NativeSocket>(socket(AF_UNIX, SOCK_STREAM, 0)));
#elif defined(__APPLE__)
  return Prepared(socket(AF_UNIX, SOCK_STREAM, 0));
#else
  return socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
#endif
}

// Whether \a native can be read (or accepted), or written if \a write,
// within \a timeout; a negative one is none.
std::expected<bool, Error> Wait(NativeSocket native, bool write,
                                std::chrono::milliseconds timeout) {
  const auto milliseconds =
      static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(
          timeout.count(), 0, std::numeric_limits<int>::max()));
#ifdef _WIN32
  WSAPOLLFD entry{Handle(native),
                  static_cast<SHORT>(write ? POLLWRNORM : POLLRDNORM), 0};
  const int ready = WSAPoll(&entry, 1, milliseconds);
#else
  pollfd entry{native, static_cast<short>(write ? POLLOUT : POLLIN), 0};
  int ready = 0;
  do {
    ready = poll(&entry, 1, milliseconds);
  } while (ready < 0 && errno == EINTR);
#endif
  if (ready < 0) {
    return Failure(ErrorCode::IoError, "poll: " + LastError());
  }
  return ready > 0;
}

// The error of the connection \a native has been making; 0 once it is made.
int ConnectError(NativeSocket native) {
  int error = 0;
#ifdef _WIN32
  int size = static_cast<int>(sizeof(error));
  if (getsockopt(Handle(native), SOL_SOCKET, SO_ERROR,
                 reinterpret_cast<char*>(&error), &size) != 0) {
    return WSAGetLastError();
  }
#else
  socklen_t size = sizeof(error);
  if (getsockopt(native, SOL_SOCKET, SO_ERROR, &error, &size) != 0) {
    return errno;
  }
#endif
  return error;
}

void CloseNative(NativeSocket native) {
#ifdef _WIN32
  (void)closesocket(Handle(native));
#else
  (void)close(native);
#endif
}

}  // namespace

std::chrono::steady_clock::time_point DeadlineAfter(
    std::chrono::milliseconds timeout) {
  const auto now = std::chrono::steady_clock::now();
  if (timeout <= std::chrono::milliseconds(0)) {
    return now;
  }
  // beyond the clock's range: never (compared in milliseconds, which a
  // huge timeout would overflow in the clock's unit)
  if (timeout >= std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::time_point::max() - now)) {
    return std::chrono::steady_clock::time_point::max();
  }
  return now + timeout;
}

std::chrono::milliseconds Left(std::chrono::steady_clock::time_point deadline) {
  const auto now = std::chrono::steady_clock::now();
  if (deadline <= now) {
    return std::chrono::milliseconds(0);
  }
  return std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
}

Socket::Socket() : fNative(kInvalid) {}

Socket::Socket(NativeSocket native) : fNative(native) {}

Socket::~Socket() { Close(); }

Socket::Socket(Socket&& other) noexcept
    : fNative(std::exchange(other.fNative, kInvalid)) {}

Socket& Socket::operator=(Socket&& other) noexcept {
  if (this != &other) {
    Close();
    fNative = std::exchange(other.fNative, kInvalid);
  }
  return *this;
}

bool Socket::IsValid() const { return fNative != kInvalid; }

void Socket::Close() {
  if (fNative != kInvalid) {
    CloseNative(std::exchange(fNative, kInvalid));
  }
}

std::expected<Socket, Error> Socket::Listen(const std::filesystem::path& path) {
  const auto address = AddressOf(path);
  if (!address.has_value()) {
    return std::unexpected(address.error());
  }
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  Socket listener(NewSocket());
  if (!listener.IsValid()) {
    return Failure(ErrorCode::IoError, "socket: " + LastError());
  }
#ifdef _WIN32
  if (bind(Handle(listener.fNative),
           reinterpret_cast<const sockaddr*>(&*address),
           sizeof(*address)) != 0 ||
      listen(Handle(listener.fNative), 4) != 0) {
    return Failure(
        ErrorCode::IoError,
        "bind " + ngui::detail::Utf8FromPath(path) + ": " + LastError());
  }
#else
  // for the user only before it listens: until listen() no one can
  // connect. No umask() around bind(): the mask is the whole process's,
  // and another thread's files would get it.
  if (bind(listener.fNative, reinterpret_cast<const sockaddr*>(&*address),
           sizeof(*address)) != 0 ||
      chmod(path.c_str(), 0600) != 0 || listen(listener.fNative, 4) != 0) {
    return Failure(
        ErrorCode::IoError,
        "bind " + ngui::detail::Utf8FromPath(path) + ": " + LastError());
  }
#endif
  return listener;
}

std::expected<Socket, Error> Socket::Connect(
    const std::filesystem::path& path, std::chrono::milliseconds timeout) {
  const auto address = AddressOf(path);
  if (!address.has_value()) {
    return std::unexpected(address.error());
  }
  Socket connection(NewSocket());
  if (!connection.IsValid()) {
    return Failure(ErrorCode::IoError, "socket: " + LastError());
  }
  const auto deadline = DeadlineAfter(timeout);
  const std::string name = ngui::detail::Utf8FromPath(path);
  const auto refused = [&name](const std::string& why) {
    return Failure(ErrorCode::NotFound, "connect " + name + ": " + why);
  };
  const auto late = [&name] {
    return Failure(
        ErrorCode::TimedOut,
        "connect " + name + ": the application takes no more connections");
  };
  while (true) {
#ifdef _WIN32
    if (connect(Handle(connection.fNative),
                reinterpret_cast<const sockaddr*>(&*address),
                sizeof(*address)) == 0) {
      return connection;
    }
    const int error = WSAGetLastError();
    const bool pending = error == WSAEWOULDBLOCK;
#else
    if (connect(connection.fNative,
                reinterpret_cast<const sockaddr*>(&*address),
                sizeof(*address)) == 0) {
      return connection;
    }
    const int error = errno;
    const bool pending = error == EINPROGRESS || error == EINTR;
#endif
    if (pending) {
      const auto writable = Wait(connection.fNative, true, Left(deadline));
      if (!writable.has_value()) {
        return std::unexpected(writable.error());
      }
      if (!*writable) {
        return late();
      }
      if (const int failed = ConnectError(connection.fNative); failed != 0) {
        return refused(std::system_category().message(failed));
      }
      return connection;
    }
#ifndef _WIN32
    // Linux: the application's queue of connections is full, and there
    // is no waiting for room but trying again
    if (error == EAGAIN) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= deadline) {
        return late();
      }
      std::this_thread::sleep_for(std::min<std::chrono::steady_clock::duration>(
          std::chrono::milliseconds(10), deadline - now));
      continue;
    }
#endif
    return refused(std::system_category().message(error));
  }
}

std::expected<std::optional<Socket>, Error> Socket::Accept(
    std::chrono::milliseconds timeout) {
  const auto readable = Wait(fNative, false, timeout);
  if (!readable.has_value()) {
    return std::unexpected(readable.error());
  }
  if (!*readable) {
    return std::nullopt;
  }
#ifdef _WIN32
  Socket accepted(NonBlocking(
      static_cast<NativeSocket>(accept(Handle(fNative), nullptr, nullptr))));
#elif defined(__APPLE__)
  Socket accepted(Prepared(accept(fNative, nullptr, nullptr)));
#else
  Socket accepted(
      accept4(fNative, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
#endif
  if (!accepted.IsValid()) {
    // the one who knocked gave up meanwhile
    if (WouldBlock()) {
      return std::nullopt;
    }
    return Failure(ErrorCode::IoError, "accept: " + LastError());
  }
  return std::optional<Socket>(std::move(accepted));
}

bool Socket::PeerIsSameUser() const {
#if defined(__linux__)
  ucred credentials{};
  socklen_t size = sizeof(credentials);
  if (getsockopt(fNative, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0) {
    return false;
  }
  return credentials.uid == getuid();
#elif defined(__APPLE__) || defined(__FreeBSD__)
  uid_t user = 0;
  gid_t group = 0;
  if (getpeereid(fNative, &user, &group) != 0) {
    return false;
  }
  return user == getuid();
#else
  return true;
#endif
}

std::expected<void, Error> Socket::WriteAll(std::span<const std::byte> bytes,
                                            std::chrono::milliseconds timeout,
                                            const std::atomic<bool>* stop) {
  // all of it within \a timeout, not each piece: a peer that takes a byte
  // now and then must not hold the connection for longer
  const auto deadline = DeadlineAfter(timeout);
  while (!bytes.empty()) {
    if (stop != nullptr && stop->load()) {
      return Failure(ErrorCode::TimedOut, "stopped");
    }
#ifdef _WIN32
    const int chunk =
        static_cast<int>(std::min<std::size_t>(bytes.size(), 1u << 20));
    const int sent = send(
        Handle(fNative), reinterpret_cast<const char*>(bytes.data()), chunk, 0);
#else
#ifdef MSG_NOSIGNAL
    const ssize_t sent =
        send(fNative, bytes.data(), bytes.size(), MSG_NOSIGNAL);
#else
    const ssize_t sent = send(fNative, bytes.data(), bytes.size(), 0);
#endif
    if (sent < 0 && errno == EINTR) {
      continue;
    }
#endif
    if (sent < 0 && WouldBlock()) {
      // the other end reads nothing for now: wait for room
      if (std::chrono::steady_clock::now() >= deadline) {
        return Failure(ErrorCode::TimedOut, "the other end takes nothing");
      }
      const auto writable =
          Wait(fNative, true, std::min(kSlice, Left(deadline)));
      if (!writable.has_value()) {
        return std::unexpected(writable.error());
      }
      continue;
    }
    if (sent <= 0) {
      return Failure(ErrorCode::IoError, "send: " + LastError());
    }
    bytes = bytes.subspan(static_cast<std::size_t>(sent));
  }
  return {};
}

std::expected<void, Error> Socket::ReadExact(std::span<std::byte> bytes,
                                             std::chrono::milliseconds timeout,
                                             const std::atomic<bool>* stop) {
  // all of it within \a timeout, not each piece: a peer that sends a byte
  // now and then must not hold the connection for longer
  const auto deadline = DeadlineAfter(timeout);
  while (!bytes.empty()) {
    if (stop != nullptr && stop->load()) {
      return Failure(ErrorCode::TimedOut, "stopped");
    }
    const auto readable =
        Wait(fNative, false, std::min(kSlice, Left(deadline)));
    if (!readable.has_value()) {
      return std::unexpected(readable.error());
    }
    if (!*readable) {
      if (std::chrono::steady_clock::now() >= deadline) {
        return Failure(ErrorCode::TimedOut, "nothing to read");
      }
      continue;
    }
#ifdef _WIN32
    const int chunk =
        static_cast<int>(std::min<std::size_t>(bytes.size(), 1u << 20));
    const int got =
        recv(Handle(fNative), reinterpret_cast<char*>(bytes.data()), chunk, 0);
#else
    const ssize_t got = recv(fNative, bytes.data(), bytes.size(), 0);
    if (got < 0 && errno == EINTR) {
      continue;
    }
#endif
    if (got == 0) {
      return Failure(ErrorCode::NotFound,
                     "the other end closed the connection");
    }
    if (got < 0 && WouldBlock()) {
      continue;
    }
    if (got < 0) {
      return Failure(ErrorCode::IoError, "recv: " + LastError());
    }
    bytes = bytes.subspan(static_cast<std::size_t>(got));
  }
  return {};
}

std::expected<std::vector<std::byte>, Error> EncodeFrame(
    const BMessage& message) {
  auto flattened = message.Flatten();
  if (!flattened.has_value()) {
    return std::unexpected(flattened.error());
  }
  if (flattened->size() > kMaxFrameSize) {
    return Failure(ErrorCode::InvalidArgument,
                   "the message is too large to send");
  }
  const auto size = static_cast<std::uint32_t>(flattened->size());
  std::vector<std::byte> frame;
  frame.reserve(4 + flattened->size());
  for (int shift = 0; shift < 32; shift += 8) {
    frame.push_back(static_cast<std::byte>((size >> shift) & 0xff));
  }
  frame.insert(frame.end(), flattened->begin(), flattened->end());
  return frame;
}

namespace {

std::uint32_t LengthOf(std::span<const std::byte> header) {
  std::uint32_t size = 0;
  for (int i = 0; i < 4; i++) {
    size |= static_cast<std::uint32_t>(header[static_cast<std::size_t>(i)])
            << (8 * i);
  }
  return size;
}

}  // namespace

std::expected<BMessage, Error> DecodeFrame(std::span<const std::byte> frame) {
  if (frame.size() < 4) {
    return Failure(ErrorCode::BadData, "a frame has a length");
  }
  const std::uint32_t size = LengthOf(frame.first(4));
  if (size > kMaxFrameSize || size != frame.size() - 4) {
    return Failure(ErrorCode::BadData, "the frame's length does not match");
  }
  return BMessage::FromFlattened(frame.subspan(4));
}

std::expected<void, Error> WriteFrame(Socket& socket, const BMessage& message,
                                      std::chrono::milliseconds timeout,
                                      const std::atomic<bool>* stop) {
  const auto frame = EncodeFrame(message);
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  return socket.WriteAll(*frame, timeout, stop);
}

std::expected<BMessage, Error> ReadFrame(Socket& socket,
                                         std::chrono::milliseconds timeout,
                                         const std::atomic<bool>* stop,
                                         std::uint32_t limit) {
  // length and payload within \a timeout
  const auto deadline = DeadlineAfter(timeout);
  std::vector<std::byte> frame(4);
  if (auto read = socket.ReadExact(frame, timeout, stop); !read) {
    return std::unexpected(read.error());
  }
  const std::uint32_t size = LengthOf(frame);
  if (size > std::min(limit, kMaxFrameSize)) {
    return Failure(ErrorCode::BadData, "the frame is too large");
  }
  frame.resize(4 + static_cast<std::size_t>(size));
  if (auto read =
          socket.ReadExact(std::span(frame).subspan(4), Left(deadline), stop);
      !read) {
    return std::unexpected(read.error());
  }
  return DecodeFrame(frame);
}

}  // namespace ngui::remote::detail
