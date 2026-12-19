/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Record & Replay (specification 20.8): the file of a recording, its frames
// and how they are read and written. The recorder of the process, which
// writes them as the events come, is recorder.cpp.

#include <libngui/remote/recording.hpp>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/private/read_file.hpp>
#include <libngui/private/utf8_path.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <cerrno>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#else
#include <fcntl.h>
#include <stdio.h>  // NOLINT(modernize-deprecated-headers): fdopen()
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ngui::remote::details {

namespace {

// The number of items of the field \a name, 0 without it.
std::int32_t count(const Message& message, std::string_view name) {
  const auto info = message.get_info(name);
  return info.has_value() ? info->count : 0;
}

std::expected<Message, Error> decode_at(std::span<const std::byte> bytes,
                                        std::size_t* offset, bool* end) {
  *end = false;
  const std::size_t left = bytes.size() - *offset;
  if (left < 4) {
    *end = true;
    return Message();
  }
  std::uint32_t size = 0;
  for (std::size_t i = 4; i-- > 0;) {
    size = (size << 8) | std::to_integer<std::uint32_t>(bytes[*offset + i]);
  }
  if (size > max_frame_size) {
    return failure(ErrorCode::bad_data,
                   "a frame of the recording is too large");
  }
  if (left - 4 < size) {
    // cut off: where the recording ends
    *end = true;
    return Message();
  }
  auto message = decode_frame(bytes.subspan(*offset, 4 + std::size_t{size}));
  *offset += 4 + std::size_t{size};
  if (!message.has_value()) {
    return failure(ErrorCode::bad_data, "a frame of the recording is damaged");
  }
  return message;
}

}  // namespace

#ifdef _WIN32
std::expected<void*, Error> user_only_descriptor() {
  HANDLE process = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process)) {
    return failure(ErrorCode::io_error, "no process token");
  }
  DWORD size = 0;
  (void)GetTokenInformation(process, TokenUser, nullptr, 0, &size);
  std::vector<std::byte> buffer(size);
  const bool got = size > 0 && GetTokenInformation(process, TokenUser,
                                                   buffer.data(), size, &size);
  CloseHandle(process);
  if (!got) {
    return failure(ErrorCode::io_error, "no user of the process");
  }
  LPWSTR sid = nullptr;
  if (!ConvertSidToStringSidW(
          reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid)) {
    return failure(ErrorCode::io_error, "no SID of the user");
  }
  const std::wstring sddl = L"D:P(A;;FA;;;" + std::wstring(sid) + L")";
  LocalFree(sid);
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
          sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) {
    return failure(ErrorCode::io_error, "no security descriptor");
  }
  return descriptor;
}
#endif

std::FILE* open_private(const std::filesystem::path& path, bool create_new) {
#ifdef _WIN32
  if (create_new) {
    std::error_code error;
    if (std::filesystem::exists(std::filesystem::symlink_status(path, error))) {
      errno = EEXIST;
      return nullptr;
    }
  }
  auto descriptor = user_only_descriptor();
  if (!descriptor.has_value()) {
    errno = EACCES;
    return nullptr;
  }
  std::FILE* file = nullptr;
  if (_wfopen_s(&file, path.c_str(), L"wb") != 0) {
    LocalFree(*descriptor);
    return nullptr;
  }
  // The access list is set by the file's name: the stream's handle may
  // write the file, not its access list. No one reads the file in between:
  // the stream shares it with nobody (_wfopen_s()), and it is empty still.
  // An existing file loses the list it had, the entries it inherited from
  // its directory included.
  PACL list = nullptr;
  BOOL present = FALSE;
  BOOL defaulted = FALSE;
  const bool is_private =
      GetSecurityDescriptorDacl(*descriptor, &present, &list, &defaulted) &&
      present &&
      SetNamedSecurityInfoW(
          const_cast<wchar_t*>(path.c_str()), SE_FILE_OBJECT,
          DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
          nullptr, nullptr, list, nullptr) == ERROR_SUCCESS;
  LocalFree(*descriptor);
  if (!is_private) {
    // a file that cannot be made private is not written; a new one goes
    // again
    (void)std::fclose(file);
    if (create_new) {
      std::error_code ignored;
      std::filesystem::remove(path, ignored);
    }
    errno = EACCES;
    return nullptr;
  }
  return file;
#else
  // POSIX's open() is variadic: only it takes the mode of a new file
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
  const int fd = open(
      path.c_str(),
      O_WRONLY | O_CREAT | O_CLOEXEC | (create_new ? O_EXCL : O_TRUNC), 0600);
  // NOLINTEND(cppcoreguidelines-pro-type-vararg)
  if (fd < 0) {
    return nullptr;
  }
  // an existing file keeps its mode: make it private as well. Only its
  // owner can: a file of another user that the user may write stays as
  // that user made it.
  (void)fchmod(fd, 0600);
  std::FILE* file = fdopen(fd, "wb");
  if (file == nullptr) {
    (void)close(fd);
  }
  return file;
#endif
}

Message start_message(const RecordingStart& start) {
  Message message(recording_start);
  (void)message.add_int32("format", recording_format);
  (void)message.add_string("signature", start.signature);
  (void)message.add_string("look", start.look);
  for (const std::string& language : start.languages) {
    (void)message.add_string("language", language);
  }
  for (const RecordedWindow& window : start.windows) {
    (void)message.add_string("window", window.title);
  }
  return message;
}

Message event_message(const RecordedEvent& event) {
  Message message(recorded_event);
  (void)message.add_int64("time", event.time.count());
  (void)message.add_int32("window", event.window);
  (void)message.add_int32("popup", event.popup);
  (void)message.add_bool("masked", event.masked);
  (void)message.add_message("event", event.message);
  return message;
}

}  // namespace ngui::remote::details

namespace ngui::remote {

std::expected<Recording, Error> Recording::read(
    std::span<const std::byte> bytes) {
  Recording recording;
  std::size_t offset = 0;
  bool end = false;
  auto first = details::decode_at(bytes, &offset, &end);
  if (!first.has_value()) {
    return std::unexpected(first.error());
  }
  if (end || first->what != details::recording_start) {
    return failure(ErrorCode::bad_data, "no recording: its start is missing");
  }
  if (first->get_int32("format", 0) != details::recording_format) {
    return failure(ErrorCode::bad_data, "a recording of another format");
  }
  recording.start.signature = first->get_string("signature", "");
  recording.start.look = first->get_string("look", "");
  for (std::int32_t i = 0; i < details::count(*first, "language"); i++) {
    recording.start.languages.emplace_back(
        first->find_string("language", i).value_or(""));
  }
  for (std::int32_t i = 0; i < details::count(*first, "window"); i++) {
    recording.start.windows.push_back(
        {std::string(first->find_string("window", i).value_or(""))});
  }

  while (true) {
    auto frame = details::decode_at(bytes, &offset, &end);
    if (!frame.has_value()) {
      return std::unexpected(frame.error());
    }
    if (end) {
      break;
    }
    auto event = frame->find_message("event");
    if (frame->what != details::recorded_event || !event.has_value()) {
      return failure(ErrorCode::bad_data,
                     "a frame of the recording is no event");
    }
    RecordedEvent recorded;
    recorded.time = Clock::Time(frame->get_int64("time", 0));
    recorded.window = frame->get_int32("window", -1);
    recorded.popup = frame->get_int32("popup", -1);
    recorded.masked = frame->get_bool("masked", false);
    recorded.message = std::move(*event);
    recording.events.push_back(std::move(recorded));
  }
  return recording;
}

std::expected<Recording, Error> Recording::load(
    const std::filesystem::path& path) {
  // The largest recording file read: days of events (an event takes about
  // a hundred bytes). A file beyond it is refused and not read into
  // memory, where its events take as much again.
  constexpr std::size_t largest_recording_file =
      std::size_t{1024} * 1024 * 1024;
  const std::optional<std::vector<char>> chars =
      ngui::details::read_file(path, largest_recording_file);
  if (!chars.has_value()) {
    return failure(ErrorCode::io_error,
                   "cannot read " + ngui::details::utf8_from_path(path) +
                       " (no readable file, or larger than 1 GiB)");
  }
  return read(std::as_bytes(std::span(*chars)));
}

std::expected<std::vector<std::byte>, Error> Recording::write() const {
  std::vector<std::byte> bytes;
  auto frame = details::encode_frame(details::start_message(start));
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  bytes.insert(bytes.end(), frame->begin(), frame->end());
  for (const RecordedEvent& event : events) {
    frame = details::encode_frame(details::event_message(event));
    if (!frame.has_value()) {
      return std::unexpected(frame.error());
    }
    bytes.insert(bytes.end(), frame->begin(), frame->end());
  }
  return bytes;
}

std::expected<void, Error> Recording::save(
    const std::filesystem::path& path) const {
  const auto bytes = write();
  if (!bytes.has_value()) {
    return std::unexpected(bytes.error());
  }
  // into a file beside it, closed (flushed) and checked, then over it: a
  // save that fails leaves the old file as it was. Private, as the
  // recorder's file: what the user typed is in it, and the rename would
  // otherwise make a recording others may read out of one they may not.
  // The file beside it is a new one of its own: a name left there (of an
  // earlier save, or another name of \a path itself) goes first, and the
  // file is made only if none has the name by then. Opened as it was, it
  // would be emptied and written through that name, the old file gone
  // before this save has succeeded (finding 6 of the defect analysis of
  // 2026-12-19).
  std::filesystem::path partial = path;
  partial += ".part";
  std::error_code stale;
  std::filesystem::remove(partial, stale);
  std::FILE* file = details::open_private(partial, true);
  bool written = file != nullptr && std::fwrite(bytes->data(), 1, bytes->size(),
                                                file) == bytes->size();
  // a C stream: closed where it ends
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  if (file != nullptr && std::fclose(file) != 0) {
    written = false;
  }
  std::error_code error;
  if (written) {
    std::filesystem::rename(partial, path, error);
  }
  if (!written || error) {
    // only a file this save made: one it could not make is not its own
    std::error_code ignored;
    if (file != nullptr) {
      std::filesystem::remove(partial, ignored);
    }
    return failure(ErrorCode::io_error,
                   "cannot write " + ngui::details::utf8_from_path(path));
  }
  return {};
}

}  // namespace ngui::remote
