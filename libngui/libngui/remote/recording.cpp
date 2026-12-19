/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Record & Replay (specification 20.8): the recorder of the process and the
// file format of ngui/Recording.h.

#include <libngui/remote/recording.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/private/read_file.hpp>
#include <libngui/private/utf8_path.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <stdio.h>  // NOLINT(modernize-deprecated-headers): fdopen()
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ngui::remote::details {

namespace {

struct Recorder {
  std::mutex lock;
  std::FILE* file = nullptr;
  std::string path;
  std::optional<Error> error;
  // the first that writing met; nothing is written
  // after it
  Clock::Time begin{};
  std::vector<std::uint64_t> start_serials;
  // the windows of the start, numbered 0 to n - 1
  std::uint64_t first_new_serial = 0;
  // the serial of window n

  Recorder() = default;
  ~Recorder() {
    if (file != nullptr) {
      // a C stream: closed where it ends
      // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
      (void)std::fclose(file);
    }
  }
  Recorder(const Recorder&) = delete;
  Recorder& operator=(const Recorder&) = delete;
  Recorder(Recorder&&) = delete;
  Recorder& operator=(Recorder&&) = delete;
};

// The running recorder. Not std::atomic<std::shared_ptr>: libc++ (Xcode's)
// does not have it; the flag keeps the check of every event cheap.
std::mutex& recorder_lock() {
  static std::mutex value;
  return value;
}
std::shared_ptr<Recorder>& running_recorder() {
  static std::shared_ptr<Recorder> value;
  return value;
}
std::atomic<bool>& recorder_runs() {
  static std::atomic<bool> value = false;
  return value;
}

std::shared_ptr<Recorder> current_recorder() {
  if (!recorder_runs().load(std::memory_order_acquire)) {
    return nullptr;
  }
  const std::scoped_lock lock(recorder_lock());
  return running_recorder();
}

// The number of the window with \a serial in the recording.
std::int32_t window_number(const Recorder& recorder, std::uint64_t serial) {
  const auto found = std::ranges::find(recorder.start_serials, serial);
  if (found != recorder.start_serials.end()) {
    return static_cast<std::int32_t>(found - recorder.start_serials.begin());
  }
  if (serial < recorder.first_new_serial) {
    return -1;
  }
  const std::uint64_t number =
      recorder.start_serials.size() + (serial - recorder.first_new_serial);
  return static_cast<std::int32_t>(std::min<std::uint64_t>(
      number, std::numeric_limits<std::int32_t>::max()));
}

void write(Recorder& recorder, const RecordedEvent& event) {
  const auto frame = encode_frame(event_message(event));
  const std::scoped_lock lock(recorder.lock);
  if (recorder.file == nullptr || recorder.error.has_value()) {
    return;
  }
  // an event too large for a frame (a drop of more than 16 MiB): the
  // recording would go on without it and replay something else
  if (!frame.has_value()) {
    recorder.error =
        Error{.code = ErrorCode::io_error,
              .message = "cannot record an event: " + frame.error().message};
    return;
  }
  // at once, so that a crash loses at most the event in hand; after a
  // failed write no more frames, they would not follow on a whole one
  if (std::fwrite(frame->data(), 1, frame->size(), recorder.file) !=
          frame->size() ||
      std::fflush(recorder.file) != 0) {
    recorder.error = Error{
        .code = ErrorCode::io_error,
        .message = "cannot write " + recorder.path + ": " +
                   std::error_code(errno, std::generic_category()).message()};
  }
}

// A file only the user may read (it may hold what they typed): created with
// mode 0600 on POSIX; on Windows the user's profile keeps others out. With
// \a create_new the file must not exist yet (POSIX: nor a symbolic link of
// its name); else an existing file is emptied and written.
std::FILE* open_private(const std::filesystem::path& path, bool create_new) {
#ifdef _WIN32
  if (create_new) {
    std::error_code error;
    if (std::filesystem::exists(std::filesystem::symlink_status(path, error))) {
      return nullptr;
    }
  }
  std::FILE* file = nullptr;
  if (_wfopen_s(&file, path.c_str(), L"wb") != 0) {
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
  // an existing file keeps its mode: make it private as well
  (void)fchmod(fd, 0600);
  std::FILE* file = fdopen(fd, "wb");
  if (file == nullptr) {
    (void)close(fd);
  }
  return file;
#endif
}

// \a text with each character a bullet, its control characters (keys that
// type none) as they are.
std::string bullets(std::string_view text) {
  std::string masked;
  for (std::size_t i = 0; i < text.size(); i++) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if (byte < 0x20 || byte == 0x7f) {
      masked += static_cast<char>(byte);
    } else if (i == 0 || (byte & 0xc0) != 0x80) {
      masked += "•";
    }
  }
  return masked;
}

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

std::expected<void, Error> start_recorder(const std::filesystem::path& path,
                                          const RecordingStart& start) {
  if (current_recorder() != nullptr) {
    return failure(ErrorCode::invalid_argument, "a recording is running");
  }
  auto recorder = std::make_shared<Recorder>();
  recorder->path = ngui::details::utf8_from_path(path);
  recorder->file = open_private(path, false);
  if (recorder->file == nullptr) {
    const int error = errno;
    return failure(
        ErrorCode::io_error,
        "cannot write " + recorder->path + ": " +
            std::error_code(error, std::generic_category()).message());
  }
  const auto frame = encode_frame(start_message(start));
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  if (std::fwrite(frame->data(), 1, frame->size(), recorder->file) !=
          frame->size() ||
      std::fflush(recorder->file) != 0) {
    return failure(ErrorCode::io_error, "cannot write " + recorder->path);
  }

  const std::vector<ngui::details::WindowEntry> windows =
      ngui::details::window_entries();
  for (const ngui::details::WindowEntry& window : windows) {
    recorder->start_serials.push_back(window.serial);
  }
  recorder->first_new_serial = ngui::details::next_window_serial();
  recorder->begin = Clock::get_default().now();
  {
    const std::scoped_lock lock(recorder_lock());
    if (running_recorder() != nullptr) {
      return failure(ErrorCode::invalid_argument, "a recording is running");
    }
    running_recorder() = recorder;
    recorder_runs().store(true, std::memory_order_release);
  }
  // the windows' frames and scales as their first events
  for (const ngui::details::WindowEntry& window : windows) {
    (void)window.messenger.send_message(window_state_request);
  }
  return {};
}

std::expected<void, Error> stop_recorder() {
  std::shared_ptr<Recorder> recorder;
  {
    const std::scoped_lock lock(recorder_lock());
    recorder = std::move(running_recorder());
    running_recorder() = nullptr;
    recorder_runs().store(false, std::memory_order_release);
  }
  if (recorder == nullptr) {
    return {};
  }
  const std::scoped_lock lock(recorder->lock);
  if (recorder->file != nullptr &&
      std::fclose(std::exchange(recorder->file, nullptr)) != 0 &&
      !recorder->error.has_value()) {
    recorder->error = Error{
        .code = ErrorCode::io_error,
        .message = "cannot write " + recorder->path + ": " +
                   std::error_code(errno, std::generic_category()).message()};
  }
  if (recorder->error.has_value()) {
    return std::unexpected(*recorder->error);
  }
  return {};
}

bool is_recording() { return recorder_runs().load(std::memory_order_acquire); }

void record_platform_event(Looper& looper, const Handler* target,
                           const Message& message) {
  const std::shared_ptr<Recorder> recorder = current_recorder();
  if (recorder == nullptr) {
    return;
  }
  RecordedEvent event;
  event.time = Clock::get_default().now() - recorder->begin;
  if (const auto* window = dynamic_cast<const Window*>(&looper)) {
    event.window =
        window_number(*recorder, ngui::details::WindowAccess::serial(*window));
    if (event.window < 0) {
      return;
    }
    event.popup = ngui::details::WindowAccess::popup_index(*window, target);
    event.masked = is_typing(message.what) &&
                   ngui::details::WindowAccess::masks_input(*window);
  }
  event.message = event.masked ? mask_typing(message) : message;
  write(*recorder, event);
}

void record_window_state(Window& window, const gfx::Rect& frame, float scale) {
  const std::shared_ptr<Recorder> recorder = current_recorder();
  if (recorder == nullptr) {
    return;
  }
  RecordedEvent event;
  event.time = Clock::get_default().now() - recorder->begin;
  event.window =
      window_number(*recorder, ngui::details::WindowAccess::serial(window));
  if (event.window < 0) {
    return;
  }
  event.message = Message(msg_window_moved);
  (void)event.message.add_point("where", {frame.x0, frame.y0});
  write(*recorder, event);
  event.message = Message(msg_window_resized);
  (void)event.message.add_float("width", frame.width());
  (void)event.message.add_float("height", frame.height());
  (void)event.message.add_float("be:scale", scale);
  write(*recorder, event);
}

bool is_typing(std::uint32_t what) {
  return what == msg_key_down || what == msg_key_up ||
         what == msg_input_method_event;
}

Message mask_typing(const Message& event) {
  Message masked(event);
  if (event.what == msg_key_down || event.what == msg_key_up) {
    const auto modifiers = ModifierFlags::from_raw(
        static_cast<std::uint32_t>(event.get_int32("modifiers", 0)));
    const bool shortcut = modifiers.has(Modifier::command) ||
                          modifiers.has(Modifier::control) ||
                          modifiers.has(Modifier::option);
    const std::int32_t items = count(event, "bytes");
    for (std::int32_t i = 0; i < items && !shortcut; i++) {
      const std::string bytes(event.find_string("bytes", i).value_or(""));
      (void)masked.replace_string("bytes", i, bullets(bytes));
    }
    if (event.has_int32("key")) {
      (void)masked.replace_int32("key", 0);
    }
  } else if (event.what == msg_input_method_event) {
    if (const auto text = event.find_string("be:string")) {
      const std::string original(*text);
      (void)masked.replace_string("be:string", bullets(original));
      // the selection's byte offsets into the masked text
      const std::int32_t items = count(event, "be:selection");
      for (std::int32_t i = 0; i < items; i++) {
        const std::int32_t offset =
            event.find_int32("be:selection", i).value_or(0);
        const std::size_t clamped =
            static_cast<std::size_t>(std::clamp<std::int32_t>(
                offset, 0, static_cast<std::int32_t>(original.size())));
        (void)masked.replace_int32(
            "be:selection", i,
            static_cast<std::int32_t>(
                bullets(original.substr(0, clamped)).size()));
      }
    }
  }
  return masked;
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
  const std::optional<std::vector<char>> chars = ngui::details::read_file(path);
  if (!chars.has_value()) {
    return failure(ErrorCode::io_error,
                   "cannot read " + ngui::details::utf8_from_path(path));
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
