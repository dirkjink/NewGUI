/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/private/local_socket.hpp>

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/private/foundation/utf8_path.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if LIBNGUI_IS(OS_WINDOWS)
#  include <libngui/private/foundation/byte_view.hpp>

#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <afunix.h>
#else
#  include <cerrno>

#  include <poll.h>
#  include <sys/socket.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <sys/un.h>
#  include <unistd.h>
#endif
#if LIBNGUI_IS(OS_MACOS)
#  include <fcntl.h>
#endif

namespace ngui::remote::details {

namespace {

#if LIBNGUI_IS(OS_WINDOWS)
const NativeSocket invalid_socket = static_cast<NativeSocket>(INVALID_SOCKET);

// Winsock is started once and never stopped: the process may use sockets
// until its end.
bool start_winsock() {
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  return started;
}

SOCKET handle(NativeSocket native) { return static_cast<SOCKET>(native); }

std::string last_error() {
  return std::system_category().message(WSAGetLastError());
}
#else
constexpr NativeSocket invalid_socket = -1;

std::string last_error() { return std::system_category().message(errno); }
#endif

// Waits are cut into slices of this, so that a stop flag is seen within a
// fifth of a second.
constexpr std::chrono::milliseconds slice(200);

// Whether the last call failed only because it would have blocked.
bool would_block() {
#if LIBNGUI_IS(OS_WINDOWS)
  return WSAGetLastError() == WSAEWOULDBLOCK;
#else
  const int error = errno;
#  if EAGAIN != EWOULDBLOCK
  if (error == EWOULDBLOCK) {
    return true;
  }
#  endif
  return error == EAGAIN;
#endif
}

#if LIBNGUI_IS(OS_WINDOWS) || LIBNGUI_IS(OS_MACOS)
// \a native, made non-blocking: every wait is a poll() with a deadline (a
// client that reads nothing must not hold a thread for ever). Linux makes
// the sockets so (SOCK_NONBLOCK).
NativeSocket non_blocking(NativeSocket native) {
  if (native == invalid_socket) {
    return native;
  }
#  if LIBNGUI_IS(OS_WINDOWS)
  u_long on = 1;
  (void)ioctlsocket(handle(native), FIONBIO, &on);
#  else
  const int flags = fcntl(native, F_GETFL);
  if (flags >= 0) {
    (void)fcntl(native, F_SETFL, flags | O_NONBLOCK);
  }
#  endif
  return native;
}
#endif

// \a address as the generic address the socket functions take, which read
// the family from its first member.
const sockaddr* socket_address(const sockaddr_un* address) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const sockaddr*>(address);
}

// The address of \a path; invalid_argument if it does not fit. UTF-8, which
// is what Windows takes in sun_path ("a Win32 UTF-8 file system path",
// Microsoft's announcement of AF_UNIX), not the code page of path.string();
// elsewhere the path's bytes as they are.
std::expected<sockaddr_un, Error> address_of(
    const std::filesystem::path& path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::string text = ngui::details::utf8_from_path(path);
  if (text.empty()) {
    return failure(ErrorCode::invalid_argument,
                   "the socket path is empty or no UTF-8");
  }
  if (text.size() >= sizeof(address.sun_path)) {
    return failure(ErrorCode::invalid_argument,
                   "the socket path is too long: " + text);
  }
  *std::ranges::copy(text, std::begin(address.sun_path)).out = '\0';
  return address;
}

#if LIBNGUI_IS(OS_MACOS)
// What Linux sets when making a socket: closed on exec, no SIGPIPE when the
// peer is gone (macOS has neither SOCK_CLOEXEC nor MSG_NOSIGNAL), and
// non-blocking.
int prepared(int native) {
  if (native >= 0) {
    (void)fcntl(native, F_SETFD, FD_CLOEXEC);
    const int on = 1;
    (void)setsockopt(native, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
  }
  return non_blocking(native);
}
#endif

NativeSocket new_socket() {
#if LIBNGUI_IS(OS_WINDOWS)
  if (!start_winsock()) {
    return invalid_socket;
  }
  return non_blocking(
      static_cast<NativeSocket>(socket(AF_UNIX, SOCK_STREAM, 0)));
#elif LIBNGUI_IS(OS_MACOS)
  return prepared(socket(AF_UNIX, SOCK_STREAM, 0));
#else
  return socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
#endif
}

// Whether \a native can be read (or accepted), or written if \a write,
// within \a timeout; a negative one is none.
std::expected<bool, Error> wait(NativeSocket native, bool write,
                                std::chrono::milliseconds timeout) {
  const auto milliseconds =
      static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(
          timeout.count(), 0, std::numeric_limits<int>::max()));
#if LIBNGUI_IS(OS_WINDOWS)
  WSAPOLLFD entry{handle(native),
                  static_cast<SHORT>(write ? POLLWRNORM : POLLRDNORM), 0};
  const int ready = WSAPoll(&entry, 1, milliseconds);
#else
  pollfd entry{.fd = native,
               .events = static_cast<short>(write ? POLLOUT : POLLIN),
               .revents = 0};
  int ready = poll(&entry, 1, milliseconds);
  while (ready < 0 && errno == EINTR) {
    ready = poll(&entry, 1, milliseconds);
  }
#endif
  if (ready < 0) {
    return failure(ErrorCode::io_error, "poll: " + last_error());
  }
  return ready > 0;
}

// The error of the connection \a native has been making; 0 once it is made.
int connect_error(NativeSocket native) {
  int error = 0;
#if LIBNGUI_IS(OS_WINDOWS)
  int size = static_cast<int>(sizeof(error));
  if (getsockopt(handle(native), SOL_SOCKET, SO_ERROR,
                 // Winsock takes the option as char*
                 // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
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

void close_native(NativeSocket native) {
#if LIBNGUI_IS(OS_WINDOWS)
  (void)closesocket(handle(native));
#else
  (void)close(native);
#endif
}

}  // namespace

std::chrono::steady_clock::time_point deadline_after(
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

std::chrono::milliseconds left(std::chrono::steady_clock::time_point deadline) {
  const auto now = std::chrono::steady_clock::now();
  if (deadline <= now) {
    return std::chrono::milliseconds(0);
  }
  return std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
}

Socket::Socket() : native_(invalid_socket) {}

Socket::Socket(NativeSocket native) : native_(native) {}

Socket::~Socket() { close(); }

Socket::Socket(Socket&& other) noexcept
    : native_(std::exchange(other.native_, invalid_socket)) {}

Socket& Socket::operator=(Socket&& other) noexcept {
  if (this != &other) {
    close();
    native_ = std::exchange(other.native_, invalid_socket);
  }
  return *this;
}

bool Socket::is_valid() const { return native_ != invalid_socket; }

void Socket::close() {
  if (native_ != invalid_socket) {
    close_native(std::exchange(native_, invalid_socket));
  }
}

std::expected<Socket, Error> Socket::listen(const std::filesystem::path& path) {
  const auto address = address_of(path);
  if (!address.has_value()) {
    return std::unexpected(address.error());
  }
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  Socket listener(new_socket());
  if (!listener.is_valid()) {
    return failure(ErrorCode::io_error, "socket: " + last_error());
  }
#if LIBNGUI_IS(OS_WINDOWS)
  if (bind(handle(listener.native_), socket_address(&*address),
           sizeof(*address)) != 0 ||
      ::listen(handle(listener.native_), 4) != 0) {
    return failure(
        ErrorCode::io_error,
        "bind " + ngui::details::utf8_from_path(path) + ": " + last_error());
  }
#else
  // for the user only before it listens: until listen() no one can
  // connect. No umask() around bind(): the mask is the whole process's,
  // and another thread's files would get it.
  if (bind(listener.native_, socket_address(&*address), sizeof(*address)) !=
          0 ||
      chmod(path.c_str(), 0600) != 0 || ::listen(listener.native_, 4) != 0) {
    return failure(
        ErrorCode::io_error,
        "bind " + ngui::details::utf8_from_path(path) + ": " + last_error());
  }
#endif
  return listener;
}

std::expected<Socket, Error> Socket::connect(
    const std::filesystem::path& path, std::chrono::milliseconds timeout) {
  const auto address = address_of(path);
  if (!address.has_value()) {
    return std::unexpected(address.error());
  }
  Socket connection(new_socket());
  if (!connection.is_valid()) {
    return failure(ErrorCode::io_error, "socket: " + last_error());
  }
  const auto deadline = deadline_after(timeout);
  const std::string name = ngui::details::utf8_from_path(path);
  const auto refused = [&name](const std::string& why) {
    return failure(ErrorCode::not_found, "connect " + name + ": " + why);
  };
  const auto late = [&name] {
    return failure(
        ErrorCode::timed_out,
        "connect " + name + ": the application takes no more connections");
  };
  while (true) {
#if LIBNGUI_IS(OS_WINDOWS)
    if (::connect(handle(connection.native_), socket_address(&*address),
                  sizeof(*address)) == 0) {
      return connection;
    }
    const int error = WSAGetLastError();
    const bool pending = error == WSAEWOULDBLOCK;
#else
    if (::connect(connection.native_, socket_address(&*address),
                  sizeof(*address)) == 0) {
      return connection;
    }
    const int error = errno;
    const bool pending = error == EINPROGRESS || error == EINTR;
#endif
    if (pending) {
      const auto writable = wait(connection.native_, true, left(deadline));
      if (!writable.has_value()) {
        return std::unexpected(writable.error());
      }
      if (!*writable) {
        return late();
      }
      if (const int failed = connect_error(connection.native_); failed != 0) {
        return refused(std::system_category().message(failed));
      }
      return connection;
    }
#if !LIBNGUI_IS(OS_WINDOWS)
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

std::expected<std::optional<Socket>, Error> Socket::accept(
    std::chrono::milliseconds timeout) const {
  const auto readable = wait(native_, false, timeout);
  if (!readable.has_value()) {
    return std::unexpected(readable.error());
  }
  if (!*readable) {
    return std::nullopt;
  }
#if LIBNGUI_IS(OS_WINDOWS)
  Socket accepted(non_blocking(
      static_cast<NativeSocket>(::accept(handle(native_), nullptr, nullptr))));
#elif LIBNGUI_IS(OS_MACOS)
  Socket accepted(prepared(::accept(native_, nullptr, nullptr)));
#else
  Socket accepted(
      ::accept4(native_, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
#endif
  if (!accepted.is_valid()) {
    // the one who knocked gave up meanwhile
    if (would_block()) {
      return std::nullopt;
    }
    return failure(ErrorCode::io_error, "accept: " + last_error());
  }
  return std::optional<Socket>(std::move(accepted));
}

bool Socket::peer_is_same_user() const {
#if LIBNGUI_IS(OS_LINUX)
  ucred credentials{};
  socklen_t size = sizeof(credentials);
  if (getsockopt(native_, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0) {
    return false;
  }
  return credentials.uid == getuid();
#elif LIBNGUI_IS(OS_MACOS) || LIBNGUI_IS(OS_FREEBSD)
  uid_t user = 0;
  gid_t group = 0;
  if (getpeereid(native_, &user, &group) != 0) {
    return false;
  }
  return user == getuid();
#else
  return true;
#endif
}

std::expected<void, Error> Socket::write_all(
    std::span<const std::byte> bytes, std::chrono::milliseconds timeout,
    const std::atomic<bool>* stop) const {
  // all of it within \a timeout, not each piece: a peer that takes a byte
  // now and then must not hold the connection for longer
  const auto deadline = deadline_after(timeout);
  while (!bytes.empty()) {
    if (stop != nullptr && stop->load()) {
      return failure(ErrorCode::timed_out, "stopped");
    }
#if LIBNGUI_IS(OS_WINDOWS)
    const int chunk =
        static_cast<int>(std::min<std::size_t>(bytes.size(), 1u << 20));
    const int sent =
        send(handle(native_), ngui::details::byte_pointer<char>(bytes.data()),
             chunk, 0);
#else
#  ifdef MSG_NOSIGNAL
    const ssize_t sent =
        ::send(native_, bytes.data(), bytes.size(), MSG_NOSIGNAL);
#  else
    const ssize_t sent = ::send(native_, bytes.data(), bytes.size(), 0);
#  endif
    if (sent < 0 && errno == EINTR) {
      continue;
    }
#endif
    if (sent < 0 && would_block()) {
      // the other end reads nothing for now: wait for room
      if (std::chrono::steady_clock::now() >= deadline) {
        return failure(ErrorCode::timed_out, "the other end takes nothing");
      }
      const auto writable =
          wait(native_, true, std::min(slice, left(deadline)));
      if (!writable.has_value()) {
        return std::unexpected(writable.error());
      }
      continue;
    }
    if (sent <= 0) {
      return failure(ErrorCode::io_error, "send: " + last_error());
    }
    bytes = bytes.subspan(static_cast<std::size_t>(sent));
  }
  return {};
}

std::expected<void, Error> Socket::read_exact(
    std::span<std::byte> bytes, std::chrono::milliseconds timeout,
    const std::atomic<bool>* stop) const {
  // all of it within \a timeout, not each piece: a peer that sends a byte
  // now and then must not hold the connection for longer
  const auto deadline = deadline_after(timeout);
  while (!bytes.empty()) {
    if (stop != nullptr && stop->load()) {
      return failure(ErrorCode::timed_out, "stopped");
    }
    const auto readable = wait(native_, false, std::min(slice, left(deadline)));
    if (!readable.has_value()) {
      return std::unexpected(readable.error());
    }
    if (!*readable) {
      if (std::chrono::steady_clock::now() >= deadline) {
        return failure(ErrorCode::timed_out, "nothing to read");
      }
      continue;
    }
#if LIBNGUI_IS(OS_WINDOWS)
    const int chunk =
        static_cast<int>(std::min<std::size_t>(bytes.size(), 1u << 20));
    const int got =
        ::recv(handle(native_),
               // Winsock reads into a char*
               // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
               reinterpret_cast<char*>(bytes.data()), chunk, 0);
#else
    const ssize_t got = ::recv(native_, bytes.data(), bytes.size(), 0);
    if (got < 0 && errno == EINTR) {
      continue;
    }
#endif
    if (got == 0) {
      return failure(ErrorCode::not_found,
                     "the other end closed the connection");
    }
    if (got < 0 && would_block()) {
      continue;
    }
    if (got < 0) {
      return failure(ErrorCode::io_error, "recv: " + last_error());
    }
    bytes = bytes.subspan(static_cast<std::size_t>(got));
  }
  return {};
}

std::expected<std::vector<std::byte>, Error> encode_frame(
    const Message& message) {
  auto flattened = message.flatten();
  if (!flattened.has_value()) {
    return std::unexpected(flattened.error());
  }
  if (flattened->size() > max_frame_size) {
    return failure(ErrorCode::invalid_argument,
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

std::uint32_t length_of(std::span<const std::byte> header) {
  std::uint32_t size = 0;
  for (int i = 0; i < 4; i++) {
    size |= static_cast<std::uint32_t>(header[static_cast<std::size_t>(i)])
            << (8 * i);
  }
  return size;
}

}  // namespace

std::expected<Message, Error> decode_frame(std::span<const std::byte> frame) {
  if (frame.size() < 4) {
    return failure(ErrorCode::bad_data, "a frame has a length");
  }
  const std::uint32_t size = length_of(frame.first(4));
  if (size > max_frame_size || size != frame.size() - 4) {
    return failure(ErrorCode::bad_data, "the frame's length does not match");
  }
  return Message::from_flattened(frame.subspan(4));
}

std::expected<void, Error> write_frame(Socket& socket, const Message& message,
                                       std::chrono::milliseconds timeout,
                                       const std::atomic<bool>* stop) {
  const auto frame = encode_frame(message);
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  return socket.write_all(*frame, timeout, stop);
}

std::expected<Message, Error> read_frame(Socket& socket,
                                         std::chrono::milliseconds timeout,
                                         const std::atomic<bool>* stop,
                                         std::uint32_t limit) {
  // length and payload within \a timeout
  const auto deadline = deadline_after(timeout);
  std::vector<std::byte> frame(4);
  if (auto read = socket.read_exact(frame, timeout, stop); !read) {
    return std::unexpected(read.error());
  }
  const std::uint32_t size = length_of(frame);
  if (size > std::min(limit, max_frame_size)) {
    return failure(ErrorCode::bad_data, "the frame is too large");
  }
  frame.resize(4 + static_cast<std::size_t>(size));
  if (auto read =
          socket.read_exact(std::span(frame).subspan(4), left(deadline), stop);
      !read) {
    return std::unexpected(read.error());
  }
  return decode_frame(frame);
}

}  // namespace ngui::remote::details
