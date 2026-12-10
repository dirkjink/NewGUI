/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Record & Replay (specification 20.8): the recorder of the process and the
// file format of ngui/Recording.h.

#include <libngui/remote/recording.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/window.hpp>

#include <libngui/private/utf8_path.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ngui::detail {

namespace {

struct Recorder {
  std::mutex lock;
  std::FILE* file = nullptr;
  std::string path;
  std::optional<Error> error;
  // the first that writing met; nothing is written
  // after it
  Clock::Time begin{};
  std::vector<std::uint64_t> startSerials;
  // the windows of the start, numbered 0 to n - 1
  std::uint64_t firstNewSerial = 0;
  // the serial of window n

  ~Recorder() {
    if (file != nullptr) {
      (void)std::fclose(file);
    }
  }
};

// The running recorder. Not std::atomic<std::shared_ptr>: libc++ (Xcode's)
// does not have it; the flag keeps the check of every event cheap.
std::mutex sRecorderLock;
std::shared_ptr<Recorder> sRecorder;
std::atomic<bool> sRecording = false;

std::shared_ptr<Recorder> CurrentRecorder() {
  if (!sRecording.load(std::memory_order_acquire)) {
    return nullptr;
  }
  const std::scoped_lock lock(sRecorderLock);
  return sRecorder;
}

// The number of the window with \a serial in the recording.
std::int32_t WindowNumber(const Recorder& recorder, std::uint64_t serial) {
  const auto found = std::ranges::find(recorder.startSerials, serial);
  if (found != recorder.startSerials.end()) {
    return static_cast<std::int32_t>(found - recorder.startSerials.begin());
  }
  if (serial < recorder.firstNewSerial) {
    return -1;
  }
  const std::uint64_t number =
      recorder.startSerials.size() + (serial - recorder.firstNewSerial);
  return static_cast<std::int32_t>(std::min<std::uint64_t>(
      number, std::numeric_limits<std::int32_t>::max()));
}

void Write(Recorder& recorder, const RecordedEvent& event) {
  const auto frame = remote::detail::EncodeFrame(EventMessage(event));
  std::scoped_lock lock(recorder.lock);
  if (recorder.file == nullptr || recorder.error.has_value()) {
    return;
  }
  // an event too large for a frame (a drop of more than 16 MiB): the
  // recording would go on without it and replay something else
  if (!frame.has_value()) {
    recorder.error = Error{ErrorCode::IoError,
                           "cannot record an event: " + frame.error().message};
    return;
  }
  // at once, so that a crash loses at most the event in hand; after a
  // failed write no more frames, they would not follow on a whole one
  if (std::fwrite(frame->data(), 1, frame->size(), recorder.file) !=
          frame->size() ||
      std::fflush(recorder.file) != 0) {
    recorder.error =
        Error{ErrorCode::IoError,
              "cannot write " + recorder.path + ": " +
                  std::error_code(errno, std::generic_category()).message()};
  }
}

// A file only the user may read (it may hold what they typed): created with
// mode 0600 on POSIX; on Windows the user's profile keeps others out.
std::FILE* OpenPrivate(const std::filesystem::path& path) {
#ifdef _WIN32
  std::FILE* file = nullptr;
  if (_wfopen_s(&file, path.c_str(), L"wb") != 0) {
    return nullptr;
  }
  return file;
#else
  const int fd =
      open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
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
std::string Bullets(std::string_view text) {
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
std::int32_t Count(const BMessage& message, std::string_view name) {
  const auto info = message.GetInfo(name);
  return info.has_value() ? info->count : 0;
}

std::expected<BMessage, Error> DecodeAt(std::span<const std::byte> bytes,
                                        std::size_t* offset, bool* end) {
  *end = false;
  const std::size_t left = bytes.size() - *offset;
  if (left < 4) {
    *end = true;
    return BMessage();
  }
  std::uint32_t size = 0;
  for (int i = 3; i >= 0; i--) {
    size = (size << 8) | std::to_integer<std::uint32_t>(bytes[*offset + i]);
  }
  if (size > remote::detail::kMaxFrameSize) {
    return Failure(ErrorCode::BadData, "a frame of the recording is too large");
  }
  if (left - 4 < size) {
    // cut off: where the recording ends
    *end = true;
    return BMessage();
  }
  auto message = remote::detail::DecodeFrame(
      bytes.subspan(*offset, 4 + std::size_t{size}));
  *offset += 4 + std::size_t{size};
  if (!message.has_value()) {
    return Failure(ErrorCode::BadData, "a frame of the recording is damaged");
  }
  return message;
}

}  // namespace

std::expected<void, Error> StartRecorder(const std::filesystem::path& path,
                                         const RecordingStart& start) {
  if (CurrentRecorder() != nullptr) {
    return Failure(ErrorCode::InvalidArgument, "a recording is running");
  }
  auto recorder = std::make_shared<Recorder>();
  recorder->path = Utf8FromPath(path);
  recorder->file = OpenPrivate(path);
  if (recorder->file == nullptr) {
    const int error = errno;
    return Failure(
        ErrorCode::IoError,
        "cannot write " + recorder->path + ": " +
            std::error_code(error, std::generic_category()).message());
  }
  const auto frame = remote::detail::EncodeFrame(StartMessage(start));
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  if (std::fwrite(frame->data(), 1, frame->size(), recorder->file) !=
          frame->size() ||
      std::fflush(recorder->file) != 0) {
    return Failure(ErrorCode::IoError, "cannot write " + recorder->path);
  }

  const std::vector<WindowEntry> windows = WindowEntries();
  for (const WindowEntry& window : windows) {
    recorder->startSerials.push_back(window.serial);
  }
  recorder->firstNewSerial = NextWindowSerial();
  recorder->begin = Clock::Default().Now();
  {
    const std::scoped_lock lock(sRecorderLock);
    if (sRecorder != nullptr) {
      return Failure(ErrorCode::InvalidArgument, "a recording is running");
    }
    sRecorder = recorder;
    sRecording.store(true, std::memory_order_release);
  }
  // the windows' frames and scales as their first events
  for (const WindowEntry& window : windows) {
    (void)window.messenger.SendMessage(kRecordWindowState);
  }
  return {};
}

std::expected<void, Error> StopRecorder() {
  std::shared_ptr<Recorder> recorder;
  {
    const std::scoped_lock lock(sRecorderLock);
    recorder = std::move(sRecorder);
    sRecorder = nullptr;
    sRecording.store(false, std::memory_order_release);
  }
  if (recorder == nullptr) {
    return {};
  }
  std::scoped_lock lock(recorder->lock);
  if (recorder->file != nullptr &&
      std::fclose(std::exchange(recorder->file, nullptr)) != 0 &&
      !recorder->error.has_value()) {
    recorder->error =
        Error{ErrorCode::IoError,
              "cannot write " + recorder->path + ": " +
                  std::error_code(errno, std::generic_category()).message()};
  }
  if (recorder->error.has_value()) {
    return std::unexpected(*recorder->error);
  }
  return {};
}

bool IsRecording() { return sRecording.load(std::memory_order_acquire); }

void RecordPlatformEvent(BLooper& looper, const BHandler* target,
                         const BMessage& message) {
  const std::shared_ptr<Recorder> recorder = CurrentRecorder();
  if (recorder == nullptr) {
    return;
  }
  RecordedEvent event;
  event.time = Clock::Default().Now() - recorder->begin;
  if (const auto* window = dynamic_cast<const BWindow*>(&looper)) {
    event.window = WindowNumber(*recorder, ngui::WindowAccess::Serial(*window));
    if (event.window < 0) {
      return;
    }
    event.popup = ngui::WindowAccess::PopupIndex(*window, target);
    event.masked =
        IsTyping(message.what) && ngui::WindowAccess::MasksInput(*window);
  }
  event.message = event.masked ? MaskTyping(message) : message;
  Write(*recorder, event);
}

void RecordWindowState(BWindow& window, const gfx::Rect& frame, float scale) {
  const std::shared_ptr<Recorder> recorder = CurrentRecorder();
  if (recorder == nullptr) {
    return;
  }
  RecordedEvent event;
  event.time = Clock::Default().Now() - recorder->begin;
  event.window = WindowNumber(*recorder, ngui::WindowAccess::Serial(window));
  if (event.window < 0) {
    return;
  }
  event.message = BMessage(kWindowMoved);
  (void)event.message.AddPoint("where", {frame.x0, frame.y0});
  Write(*recorder, event);
  event.message = BMessage(kWindowResized);
  (void)event.message.AddFloat("width", frame.Width());
  (void)event.message.AddFloat("height", frame.Height());
  (void)event.message.AddFloat("be:scale", scale);
  Write(*recorder, event);
}

bool IsTyping(std::uint32_t what) {
  return what == kKeyDown || what == kKeyUp || what == kInputMethodEvent;
}

BMessage MaskTyping(const BMessage& event) {
  BMessage masked(event);
  if (event.what == kKeyDown || event.what == kKeyUp) {
    const auto modifiers = BModifierFlags::FromRaw(
        static_cast<std::uint32_t>(event.GetInt32("modifiers", 0)));
    const bool shortcut = modifiers.Has(BModifier::Command) ||
                          modifiers.Has(BModifier::Control) ||
                          modifiers.Has(BModifier::Option);
    const std::int32_t count = Count(event, "bytes");
    for (std::int32_t i = 0; i < count && !shortcut; i++) {
      const std::string bytes(event.FindString("bytes", i).value_or(""));
      (void)masked.ReplaceString("bytes", i, Bullets(bytes));
    }
    if (event.HasInt32("key")) {
      (void)masked.ReplaceInt32("key", 0);
    }
  } else if (event.what == kInputMethodEvent) {
    if (const auto text = event.FindString("be:string")) {
      const std::string original(*text);
      (void)masked.ReplaceString("be:string", Bullets(original));
      // the selection's byte offsets into the masked text
      const std::int32_t count = Count(event, "be:selection");
      for (std::int32_t i = 0; i < count; i++) {
        const std::int32_t offset =
            event.FindInt32("be:selection", i).value_or(0);
        const std::size_t clamped =
            static_cast<std::size_t>(std::clamp<std::int32_t>(
                offset, 0, static_cast<std::int32_t>(original.size())));
        (void)masked.ReplaceInt32(
            "be:selection", i,
            static_cast<std::int32_t>(
                Bullets(original.substr(0, clamped)).size()));
      }
    }
  }
  return masked;
}

BMessage StartMessage(const RecordingStart& start) {
  BMessage message(kRecordingStart);
  (void)message.AddInt32("format", kRecordingFormat);
  (void)message.AddString("signature", start.signature);
  (void)message.AddString("look", start.look);
  for (const std::string& language : start.languages) {
    (void)message.AddString("language", language);
  }
  for (const RecordedWindow& window : start.windows) {
    (void)message.AddString("window", window.title);
  }
  return message;
}

BMessage EventMessage(const RecordedEvent& event) {
  BMessage message(kRecordedEvent);
  (void)message.AddInt64("time", event.time.count());
  (void)message.AddInt32("window", event.window);
  (void)message.AddInt32("popup", event.popup);
  (void)message.AddBool("masked", event.masked);
  (void)message.AddMessage("event", event.message);
  return message;
}

}  // namespace ngui::detail

namespace ngui {

std::expected<Recording, Error> Recording::Read(
    std::span<const std::byte> bytes) {
  Recording recording;
  std::size_t offset = 0;
  bool end = false;
  auto first = detail::DecodeAt(bytes, &offset, &end);
  if (!first.has_value()) {
    return std::unexpected(first.error());
  }
  if (end || first->what != detail::kRecordingStart) {
    return Failure(ErrorCode::BadData, "no recording: its start is missing");
  }
  if (first->GetInt32("format", 0) != detail::kRecordingFormat) {
    return Failure(ErrorCode::BadData, "a recording of another format");
  }
  recording.start.signature = first->GetString("signature", "");
  recording.start.look = first->GetString("look", "");
  for (std::int32_t i = 0; i < detail::Count(*first, "language"); i++) {
    recording.start.languages.emplace_back(
        first->FindString("language", i).value_or(""));
  }
  for (std::int32_t i = 0; i < detail::Count(*first, "window"); i++) {
    recording.start.windows.push_back(
        {std::string(first->FindString("window", i).value_or(""))});
  }

  while (true) {
    auto frame = detail::DecodeAt(bytes, &offset, &end);
    if (!frame.has_value()) {
      return std::unexpected(frame.error());
    }
    if (end) {
      break;
    }
    auto event = frame->FindMessage("event");
    if (frame->what != detail::kRecordedEvent || !event.has_value()) {
      return Failure(ErrorCode::BadData,
                     "a frame of the recording is no event");
    }
    RecordedEvent recorded;
    recorded.time = Clock::Time(frame->GetInt64("time", 0));
    recorded.window = frame->GetInt32("window", -1);
    recorded.popup = frame->GetInt32("popup", -1);
    recorded.masked = frame->GetBool("masked", false);
    recorded.message = std::move(*event);
    recording.events.push_back(std::move(recorded));
  }
  return recording;
}

std::expected<Recording, Error> Recording::Load(
    const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return Failure(ErrorCode::IoError,
                   "cannot read " + detail::Utf8FromPath(path));
  }
  std::vector<char> chars((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
  if (file.bad()) {
    return Failure(ErrorCode::IoError,
                   "cannot read " + detail::Utf8FromPath(path));
  }
  return Read(std::as_bytes(std::span(chars)));
}

std::expected<std::vector<std::byte>, Error> Recording::Write() const {
  std::vector<std::byte> bytes;
  auto frame = remote::detail::EncodeFrame(detail::StartMessage(start));
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  bytes.insert(bytes.end(), frame->begin(), frame->end());
  for (const RecordedEvent& event : events) {
    frame = remote::detail::EncodeFrame(detail::EventMessage(event));
    if (!frame.has_value()) {
      return std::unexpected(frame.error());
    }
    bytes.insert(bytes.end(), frame->begin(), frame->end());
  }
  return bytes;
}

std::expected<void, Error> Recording::Save(
    const std::filesystem::path& path) const {
  const auto bytes = Write();
  if (!bytes.has_value()) {
    return std::unexpected(bytes.error());
  }
  // into a file beside it, closed (flushed) and checked, then over it: a
  // save that fails leaves the old file as it was. Private, as the
  // recorder's file: what the user typed is in it, and the rename would
  // otherwise make a recording others may read out of one they may not.
  std::filesystem::path partial = path;
  partial += ".part";
  std::FILE* file = detail::OpenPrivate(partial);
  bool written = file != nullptr && std::fwrite(bytes->data(), 1, bytes->size(),
                                                file) == bytes->size();
  if (file != nullptr && std::fclose(file) != 0) {
    written = false;
  }
  std::error_code error;
  if (written) {
    std::filesystem::rename(partial, path, error);
  }
  if (!written || error) {
    std::error_code ignored;
    std::filesystem::remove(partial, ignored);
    return Failure(ErrorCode::IoError,
                   "cannot write " + detail::Utf8FromPath(path));
  }
  return {};
}

}  // namespace ngui
