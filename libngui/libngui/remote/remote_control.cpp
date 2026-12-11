/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/remote_control.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include <libngui/app_defs.hpp>
#include <libngui/property_info.hpp>

#include <libngui/private/environment.hpp>
#include <libngui/private/utf8_path.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/remote/private/remote_source.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <bcrypt.h>
#include <sddl.h>
// windows.h makes SendMessage a macro; BMessenger has a method of that name
#undef SendMessage
#else
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#endif

namespace ngui::remote {

namespace {

using namespace std::chrono_literals;

// How long the application may take to answer one request.
constexpr auto reply_timeout = 10s;

// How soon a wait for the application's reply sees that remote control
// stops.
constexpr auto stop_slice = 200ms;

// How long a connection may take for its next request (silence included)
// before it is closed.
constexpr auto idle_timeout = 60s;

// How long a new connection has to send its remote_hello, all of it.
constexpr auto hello_timeout = 5s;

// How long a client may take to read an answer before it is closed.
constexpr auto write_timeout = 10s;

// How long to wait after a connection could not be accepted.
constexpr auto accept_pause = 200ms;

// The token's random bytes; it is twice as many hexadecimal digits.
constexpr std::size_t token_bytes = 32;

#ifndef _WIN32
// \a directory, made with mode 0700 if missing; InvalidArgument unless it
// is a directory of the user's that no one else may enter.
std::expected<std::filesystem::path, Error> private_directory(
    const std::filesystem::path& directory) {
  if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST) {
    return Failure(ErrorCode::IoError,
                   "cannot make " + ngui::detail::Utf8FromPath(directory));
  }
  struct stat status{};
  if (lstat(directory.c_str(), &status) != 0 || !S_ISDIR(status.st_mode) ||
      status.st_uid != getuid() || (status.st_mode & 0077) != 0) {
    return Failure(ErrorCode::InvalidArgument,
                   ngui::detail::Utf8FromPath(directory) +
                       " is not a private directory of the user's");
  }
  return directory;
}
#endif

bool is_running(std::int64_t process) {
  if (process <= 0) {
    return false;
  }
#ifdef _WIN32
  HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                              static_cast<DWORD>(process));
  if (handle == nullptr) {
    return false;
  }
  DWORD code = 0;
  const bool running =
      GetExitCodeProcess(handle, &code) != 0 && code == STILL_ACTIVE;
  CloseHandle(handle);
  return running;
#else
  return kill(static_cast<pid_t>(process), 0) == 0 || errno == EPERM;
#endif
}

// Whether \a a and \b b are equal, in a time that depends only on their
// lengths: a wrong token must not tell how much of it was right.
bool same_token(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  unsigned char difference = 0;
  for (std::size_t i = 0; i < a.size(); i++) {
    difference |= static_cast<unsigned char>(a[i] ^ b[i]);
  }
  return difference == 0;
}

}  // namespace

std::expected<std::filesystem::path, Error> default_directory() {
#ifdef _WIN32
  // wide: the narrow environment is in the code page, which may lack
  // characters of the user's profile path
  wchar_t* local = nullptr;
  std::size_t length = 0;
  if (_wdupenv_s(&local, &length, L"LOCALAPPDATA") != 0 || local == nullptr) {
    return Failure(ErrorCode::NotFound, "no LOCALAPPDATA");
  }
  const std::wstring local_path(local);
  std::free(local);
  if (local_path.empty()) {
    return Failure(ErrorCode::NotFound, "no LOCALAPPDATA");
  }
  std::filesystem::path directory =
      std::filesystem::path(local_path) / "ngui" / "remote";
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) {
    return Failure(ErrorCode::IoError,
                   "cannot make " + ngui::detail::Utf8FromPath(directory));
  }
  return directory;
#else
  if (const auto runtime = ngui::detail::EnvironmentVariable("XDG_RUNTIME_DIR");
      runtime.has_value() && !runtime->empty()) {
    return private_directory(std::filesystem::path(*runtime) / "ngui");
  }
  return private_directory(std::filesystem::path("/tmp") /
                           ("ngui-" + std::to_string(getuid())));
#endif
}

std::filesystem::path endpoint_path(const std::filesystem::path& directory,
                                    std::string_view signature,
                                    std::int64_t process) {
  std::string name(signature);
  std::ranges::replace(name, '/', '_');
  return directory / ("ngui-" + name + "-" + std::to_string(process) + ".sock");
}

std::filesystem::path token_path(const std::filesystem::path& socket) {
  std::filesystem::path path = socket;
  path.replace_extension(".token");
  return path;
}

std::vector<Endpoint> list_applications(
    const std::filesystem::path& directory) {
  std::filesystem::path where = directory;
  if (where.empty()) {
    const auto found = default_directory();
    if (!found.has_value()) {
      return {};
    }
    where = *found;
  }
  std::vector<Endpoint> endpoints;
  std::error_code error;
  // increment(error), not ++: that one throws
  for (std::filesystem::directory_iterator entry(where, error), entries_end;
       !error && entry != entries_end; entry.increment(error)) {
    const std::string name =
        ngui::detail::Utf8FromPath(entry->path().filename());
    if (!name.starts_with("ngui-") || !name.ends_with(".sock")) {
      continue;
    }
    const std::string_view stem =
        std::string_view(name).substr(5, name.size() - 10);
    const std::size_t dash = stem.rfind('-');
    if (dash == std::string_view::npos) {
      continue;
    }
    std::int64_t process = 0;
    const std::string_view digits = stem.substr(dash + 1);
    const auto [end, parsed] =
        std::from_chars(digits.data(), digits.data() + digits.size(), process);
    if (parsed != std::errc() || end != digits.data() + digits.size() ||
        !is_running(process)) {
      continue;
    }
    // a signature has one slash, between type and subtype; the type has no
    // underscore
    std::string signature(stem.substr(0, dash));
    if (const std::size_t slash = signature.find('_');
        slash != std::string::npos) {
      signature[slash] = '/';
    }
    endpoints.push_back({std::move(signature), process, entry->path()});
  }
  std::ranges::sort(endpoints, {}, &Endpoint::path);
  return endpoints;
}

// #pragma mark - Client

struct Client::Data {
  details::Socket socket;
};

Client::Client() : data_(std::make_unique<Data>()) {}

Client::~Client() = default;
Client::Client(Client&& other) noexcept = default;
Client& Client::operator=(Client&& other) noexcept = default;

std::expected<Client, Error> Client::connect(
    const std::filesystem::path& path, std::chrono::milliseconds timeout) {
  const auto token = details::read_token(token_path(path));
  if (!token.has_value()) {
    return std::unexpected(token.error());
  }
  // the whole of it within \a timeout
  const auto deadline = details::deadline_after(timeout);
  auto socket = details::Socket::connect(path, details::left(deadline));
  if (!socket.has_value()) {
    return std::unexpected(socket.error());
  }
  BMessage hello(remote_hello);
  (void)hello.AddString("token", *token);
  if (auto written =
          details::write_frame(*socket, hello, details::left(deadline));
      !written) {
    return std::unexpected(written.error());
  }
  const auto welcome = details::read_frame(*socket, details::left(deadline));
  if (!welcome.has_value()) {
    // closed without an answer: the token was not the application's
    if (welcome.error().code == ErrorCode::NotFound) {
      return Failure(ErrorCode::InvalidArgument,
                     "the application at " + ngui::detail::Utf8FromPath(path) +
                         " refused the token");
    }
    return std::unexpected(welcome.error());
  }
  if (welcome->what != remote_welcome) {
    return Failure(ErrorCode::BadData,
                   "no welcome from " + ngui::detail::Utf8FromPath(path));
  }
  Client client;
  client.data_->socket = std::move(*socket);
  return client;
}

std::expected<BMessage, Error> Client::send(const BMessage& message,
                                            std::chrono::milliseconds timeout) {
  if (!data_->socket.is_valid()) {
    return Failure(ErrorCode::NotFound, "not connected");
  }
  const auto deadline = details::deadline_after(timeout);
  const auto written = details::write_frame(data_->socket, message, timeout);
  std::expected<BMessage, Error> reply =
      written.has_value()
          ? details::read_frame(data_->socket, details::left(deadline))
          : std::expected<BMessage, Error>(std::unexpected(written.error()));
  // after an error the stream may be out of step (a late reply, half a
  // frame): the protocol has no request ids, so the next send() would
  // take what is left of it for its reply
  if (!reply.has_value()) {
    data_->socket.close();
  }
  return reply;
}

// #pragma mark - Server

namespace details {

bool is_remote_command(std::uint32_t what) {
  return what == kGetProperty || what == kSetProperty ||
         what == kCreateProperty || what == kDeleteProperty ||
         what == kCountProperties || what == kExecuteProperty ||
         what == kGetSupportedSuites;
}

std::expected<std::string, Error> new_token() {
  std::array<unsigned char, token_bytes> bytes{};
#ifdef _WIN32
  if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, bytes.data(),
                                      static_cast<ULONG>(bytes.size()),
                                      BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
    return Failure(ErrorCode::IoError, "no random bytes for the token");
  }
#else
  if (getentropy(bytes.data(), bytes.size()) != 0) {
    return Failure(ErrorCode::IoError, "no random bytes for the token");
  }
#endif
  constexpr std::string_view digits = "0123456789abcdef";
  std::string token;
  token.reserve(2 * bytes.size());
  for (const unsigned char byte : bytes) {
    token.push_back(digits[byte >> 4]);
    token.push_back(digits[byte & 0xf]);
  }
  return token;
}

#ifdef _WIN32
// A security descriptor whose access list grants only the user, all of it,
// and inherits nothing (SDDL "D:P(A;;FA;;;<the user's SID>)"); LocalFree()
// it.
std::expected<PSECURITY_DESCRIPTOR, Error> user_only_descriptor() {
  HANDLE process = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process)) {
    return Failure(ErrorCode::IoError, "no process token");
  }
  DWORD size = 0;
  (void)GetTokenInformation(process, TokenUser, nullptr, 0, &size);
  std::vector<std::byte> buffer(size);
  const bool got = size > 0 && GetTokenInformation(process, TokenUser,
                                                   buffer.data(), size, &size);
  CloseHandle(process);
  if (!got) {
    return Failure(ErrorCode::IoError, "no user of the process");
  }
  LPWSTR sid = nullptr;
  if (!ConvertSidToStringSidW(
          reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid)) {
    return Failure(ErrorCode::IoError, "no SID of the user");
  }
  const std::wstring sddl = L"D:P(A;;FA;;;" + std::wstring(sid) + L")";
  LocalFree(sid);
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
          sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) {
    return Failure(ErrorCode::IoError, "no security descriptor");
  }
  return descriptor;
}
#endif

std::expected<void, Error> write_token(const std::filesystem::path& path,
                                       std::string_view token) {
  // a file left by a process that had the same id is replaced; the new
  // one is made, not opened, so no link can lead the token elsewhere
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
#ifdef _WIN32
  auto descriptor = user_only_descriptor();
  if (!descriptor.has_value()) {
    return std::unexpected(descriptor.error());
  }
  SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), *descriptor,
                                 FALSE};
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, &attributes,
                            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  LocalFree(*descriptor);
  if (file == INVALID_HANDLE_VALUE) {
    return Failure(ErrorCode::IoError,
                   "cannot make " + ngui::detail::Utf8FromPath(path));
  }
  DWORD written = 0;
  const bool wrote =
      WriteFile(file, token.data(), static_cast<DWORD>(token.size()), &written,
                nullptr) &&
      written == token.size();
  CloseHandle(file);
#else
  const int file = open(
      path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (file < 0) {
    return Failure(ErrorCode::IoError,
                   "cannot make " + ngui::detail::Utf8FromPath(path));
  }
  const bool wrote =
      fchmod(file, 0600) == 0 && write(file, token.data(), token.size()) ==
                                     static_cast<ssize_t>(token.size());
  close(file);
#endif
  if (!wrote) {
    std::filesystem::remove(path, ignored);
    return Failure(ErrorCode::IoError,
                   "cannot write " + ngui::detail::Utf8FromPath(path));
  }
  return {};
}

std::expected<std::string, Error> read_token(
    const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
      return Failure(ErrorCode::NotFound,
                     "no token at " + ngui::detail::Utf8FromPath(path));
    }
    return Failure(ErrorCode::IoError,
                   "cannot read " + ngui::detail::Utf8FromPath(path));
  }
  std::string token(2 * token_bytes + 1, '\0');
  file.read(token.data(), static_cast<std::streamsize>(token.size()));
  token.resize(static_cast<std::size_t>(file.gcount()));
  if (token.size() != 2 * token_bytes) {
    return Failure(ErrorCode::BadData,
                   "no token in " + ngui::detail::Utf8FromPath(path));
  }
  return token;
}

RemoteServer::RemoteServer(std::filesystem::path path, std::string token,
                           Socket listener, BMessenger application)
    : path_(std::move(path)),
      token_(std::move(token)),
      listener_(std::move(listener)),
      application_(std::move(application)) {}

std::expected<std::unique_ptr<RemoteServer>, Error> RemoteServer::start(
    const std::filesystem::path& path, const BMessenger& application) {
  auto token = new_token();
  if (!token.has_value()) {
    return std::unexpected(token.error());
  }
  // the token before the socket: whoever finds the socket can find it
  if (auto written = write_token(token_path(path), *token); !written) {
    return std::unexpected(written.error());
  }
  auto listener = Socket::listen(path);
  if (!listener.has_value()) {
    std::error_code ignored;
    std::filesystem::remove(token_path(path), ignored);
    return std::unexpected(listener.error());
  }
  std::unique_ptr<RemoteServer> server(new RemoteServer(
      path, std::move(*token), std::move(*listener), application));
  server->thread_ = std::thread([raw = server.get()] { raw->run(); });
  return server;
}

RemoteServer::~RemoteServer() {
  stop_ = true;
  if (thread_.joinable()) {
    thread_.join();
  }
  listener_.close();
  std::error_code ignored;
  std::filesystem::remove(path_, ignored);
  std::filesystem::remove(token_path(path_), ignored);
}

const std::filesystem::path& RemoteServer::path() const { return path_; }

// One connection at a time: remote control is a person's tool or a test's,
// not a server for many.
void RemoteServer::run() {
  while (!stop_.load()) {
    auto accepted = listener_.accept(200ms);
    if (!accepted.has_value()) {
      // a connection that failed (no file descriptor left, a client
      // that gave up) does not end remote control
      std::this_thread::sleep_for(accept_pause);
      continue;
    }
    if (!accepted->has_value()) {
      continue;
    }
    Socket connection = std::move(**accepted);
    if (!connection.peer_is_same_user() || !welcome(connection)) {
      continue;
    }
    serve(connection);
  }
}

// The first frame must be remote_hello with the token (24.14), no larger
// than a hello needs; otherwise the connection closes without an answer.
bool RemoteServer::welcome(Socket& connection) {
  const auto hello =
      read_frame(connection, hello_timeout, &stop_, max_hello_size);
  if (!hello.has_value() || hello->what != remote_hello ||
      !same_token(hello->GetString("token", ""), token_)) {
    return false;
  }
  return write_frame(connection, BMessage(remote_welcome), write_timeout,
                     &stop_)
      .has_value();
}

// BMessenger::SendMessage() with a reply, but a wait that ends within
// stop_slice once stop_ is set: the application's own thread may be the one
// that stops remote control (DisableRemoteControl() in a handler) and then
// waits for this thread, so it cannot answer meanwhile.
std::expected<BMessage, Error> RemoteServer::ask_application(BMessage request) {
  // from another process (BMessage::IsSourceRemote())
  auto message = std::make_unique<BMessage>(std::move(request));
  RemoteSourceMark::set(*message);
  const auto waiter = std::make_shared<ReplyWaiter>();
  RemoteSourceMark::await_reply(*message, waiter);
  if (auto sent = application_.ForwardMessage(std::move(message)); !sent) {
    return std::unexpected(sent.error());
  }
  const auto deadline = std::chrono::steady_clock::now() + reply_timeout;
  while (!stop_.load()) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) {
      return Failure(ErrorCode::TimedOut, "no reply in time");
    }
    std::optional<BMessage> reply =
        waiter->Wait(std::min<std::chrono::microseconds>(
            stop_slice, std::chrono::duration_cast<std::chrono::microseconds>(
                            deadline - now)));
    if (reply.has_value()) {
      return std::move(*reply);
    }
  }
  return Failure(ErrorCode::TimedOut, "remote control stopped");
}

void RemoteServer::serve(Socket& connection) {
  while (!stop_.load()) {
    auto request = read_frame(connection, idle_timeout, &stop_);
    if (!request.has_value()) {
      // an answer for a frame that is no message; then close
      if (request.error().code == ErrorCode::BadData) {
        BMessage reply(kMessageNotUnderstood);
        (void)reply.AddInt32("error",
                             ScriptingStatus(std::unexpected(request.error())));
        (void)reply.AddString("message", request.error().message);
        (void)write_frame(connection, reply, write_timeout, &stop_);
      }
      return;
    }
    BMessage reply(kMessageNotUnderstood);
    if (!is_remote_command(request->what)) {
      (void)reply.AddInt32(
          "error",
          ScriptingStatus(std::unexpected(Error{ErrorCode::NotSupported, ""})));
      (void)reply.AddString("message",
                            "remote control takes scripting messages only");
    } else if (auto answer = ask_application(std::move(*request));
               answer.has_value()) {
      reply = std::move(*answer);
    } else {
      (void)reply.AddInt32("error",
                           ScriptingStatus(std::unexpected(answer.error())));
      (void)reply.AddString("message", answer.error().message);
    }
    // not for ever: a client that reads nothing must not keep the
    // application from quitting
    if (!write_frame(connection, reply, write_timeout, &stop_).has_value()) {
      return;
    }
  }
}

}  // namespace details

}  // namespace ngui::remote
