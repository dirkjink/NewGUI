/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Record & Replay (specification 20.8): the recorder of the process. What it
// writes, and how a recording is read, is Recording's (Recording::read(),
// Recording::save(), start_message(), event_message()).

#include <libngui/remote/private/recorder.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/private/foundation/utf8_path.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/recording.hpp>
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
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui::remote::details {

namespace {

// The recorder of a running recording.
//
// Invariant: lock guards file, error and state_told, which the loopers'
// threads (the windows' and the application's, whose events are window -1)
// use through write() and claim_state(), and which stop_recorder() closes;
// the destructor, which runs for the last owner, alone touches them without
// it. The other members are const: they are fixed when the recorder is
// made, before another thread can reach it, and are read without the lock
// on every thread. recorder_lock() and a recorder's lock are never held
// together: a recorder's lock is taken only after recorder_lock() was left
// (current_recorder(), stop_recorder()). write() reads Clock::get_default()
// with lock held, so a clock's now() must not record.
struct Recorder {
  Recorder(File opened, std::string name, Clock::Time start,
           std::vector<std::uint64_t> serials, std::uint64_t next_serial)
      : file(std::move(opened)),
        state_told(serials.size(), false),
        path(std::move(name)),
        begin(start),
        start_serials(std::move(serials)),
        first_new_serial(next_serial) {}
  ~Recorder() = default;
  Recorder(const Recorder&) = delete;
  Recorder& operator=(const Recorder&) = delete;
  Recorder(Recorder&&) = delete;
  Recorder& operator=(Recorder&&) = delete;

  std::mutex lock;
  // guarded by lock: the open file, nullptr once the recording has stopped
  File file;
  // guarded by lock: the first error that writing met; nothing is written
  // after it
  std::optional<Error> error;
  // guarded by lock: for each window of the start, whether its frame and
  // scale are recorded (claim_state())
  std::vector<bool> state_told;
  // the file's name, for the messages of errors
  const std::string path;
  // when the recording began, by Clock::get_default()
  const Clock::Time begin;
  // the serials of the windows of the start, which are numbered 0 to n - 1
  const std::vector<std::uint64_t> start_serials;
  // the serial of window n, the first one made after the start
  const std::uint64_t first_new_serial;
};

// The running recorder.
// Workaround (libc++ without __cpp_lib_atomic_shared_ptr, Xcode's): a lock
// and a pointer, not std::atomic<std::shared_ptr>, which that libc++ does not
// have; the flag keeps the check of every event cheap. The lock can go once
// the oldest libc++ of the matrix (Xcode 16's) defines
// __cpp_lib_atomic_shared_ptr, as at LookRegistry::current_lock_.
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

// The loopers' way to the running recorder. It has no state of its own, so
// it may live until the process ends, as its interface asks; the recorder
// itself lives as long as a call uses it (current_recorder()).
class RecorderObserver final : public ngui::details::PlatformEventObserver {
 public:
  void platform_event(Looper& looper, const Handler* target,
                      const Message& message) override {
    record_platform_event(looper, target, message);
  }
  void window_state(Window& window, const gfx::Rect& frame,
                    float scale) override {
    record_window_state(window, frame, scale);
  }
};
RecorderObserver& recorder_observer() {
  // Never destroyed: a looper's thread may still call it while the process
  // ends.
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  static RecorderObserver& value = *new RecorderObserver;
  return value;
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

// Writes \a event with the time of now. The time is taken and the event
// encoded with the lock held, so that the events are in the file in the
// order of their times, whichever threads record them: the windows record
// on their own threads, and an event that took its time before the lock
// stood behind later ones that were encoded faster.
void write(Recorder& recorder, RecordedEvent event) {
  const std::scoped_lock lock(recorder.lock);
  if (recorder.file == nullptr || recorder.error.has_value()) {
    return;
  }
  event.time = Clock::get_default().now() - recorder.begin;
  const auto frame = encode_frame(event_message(event));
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
  if (std::fwrite(frame->data(), 1, frame->size(), recorder.file.get()) !=
          frame->size() ||
      std::fflush(recorder.file.get()) != 0) {
    recorder.error = Error{
        .code = ErrorCode::io_error,
        .message = "cannot write " + recorder.path + ": " +
                   std::error_code(errno, std::generic_category()).message()};
  }
}

// Whether the caller is the one to record the state of the window \a number
// of the start: true once for each of them. The state is the first that the
// recording holds of a window (recording.hpp). It is recorded when the
// window gets to the recorder's request, or before the first event that the
// window records, whichever comes first: an event that waited in the
// window's queue when the recording began comes before the request.
bool claim_state(Recorder& recorder, std::int32_t number) {
  const std::scoped_lock lock(recorder.lock);
  const auto index = static_cast<std::size_t>(number);
  if (number < 0 || index >= recorder.state_told.size() ||
      recorder.state_told[index]) {
    return false;
  }
  recorder.state_told[index] = true;
  return true;
}

// Writes the frame and scale of the window \a number as its events
// msg_window_moved and msg_window_resized.
void write_state(Recorder& recorder, std::int32_t number,
                 const gfx::Rect& frame, float scale) {
  RecordedEvent event;
  event.window = number;
  event.message = Message(msg_window_moved);
  (void)event.message.add_point("where", {frame.x0, frame.y0});
  write(recorder, event);
  event.message = Message(msg_window_resized);
  (void)event.message.add_float("width", frame.width());
  (void)event.message.add_float("height", frame.height());
  (void)event.message.add_float("be:scale", scale);
  write(recorder, event);
}

// \a text with each character a bullet, its control characters (keys that
// type none) as they are.
std::string bullets(std::string_view text) {
  std::string masked;
  for (std::size_t i = 0; i < text.size(); i++) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if (byte < 0x20 || byte == 0x7f) {
      masked += static_cast<char>(byte);
    } else if (i == 0 || !ngui::details::is_utf8_continuation(text[i])) {
      masked += "•";
    }
  }
  return masked;
}

// Whether \a text has a character: a byte that is no control character.
// The bytes of a key that types nothing are control characters only
// (Backspace, an arrow, a function key).
bool has_character(std::string_view text) {
  return std::ranges::any_of(text, [](char unit) {
    const auto byte = static_cast<unsigned char>(unit);
    return byte >= 0x20 && byte != 0x7f;
  });
}

// The number of items of the field \a name, 0 without it.
std::int32_t count(const Message& message, std::string_view name) {
  const auto info = message.get_info(name);
  return info.has_value() ? info->count : 0;
}

}  // namespace

std::expected<void, Error> start_recorder(const std::filesystem::path& path,
                                          const RecordingStart& start) {
  if (current_recorder() != nullptr) {
    return failure(ErrorCode::invalid_argument, "a recording is running");
  }
  // The windows as they are now: the recorder numbers them from these
  // serials, and it cannot change them once it is made. Other threads make
  // and destroy windows meanwhile, so the windows of the start are one
  // reading of the list, cut at the serial the next window had before it:
  // a window made since then, in the list or not, has a serial from there
  // on and is numbered as one made during the recording. The titles the
  // start tells and the serials are of the same windows.
  const std::uint64_t first_new_serial = ngui::details::next_window_serial();
  std::vector<ngui::details::WindowEntry> windows =
      ngui::details::window_entries();
  std::erase_if(windows,
                [first_new_serial](const ngui::details::WindowEntry& window) {
                  return window.serial >= first_new_serial;
                });
  std::vector<std::uint64_t> serials;
  serials.reserve(windows.size());
  RecordingStart told = start;
  told.windows.clear();
  for (const ngui::details::WindowEntry& window : windows) {
    serials.push_back(window.serial);
    told.windows.push_back({window.title});
  }
  const Clock::Time begin = Clock::get_default().now();

  std::string name = ngui::details::utf8_from_path(path);
  // The file is a new one, as Recording::save() makes it: an existing file
  // of the name, or a link, goes first, so that nothing of it carries over,
  // neither its owner nor its mode nor its access list. Written in place, a
  // file of another user that the user may write kept its owner and its
  // mode, and others could read what was typed. A file that the user may
  // not remove is not written.
  std::error_code removed;
  (void)std::filesystem::remove(path, removed);
  if (removed) {
    return failure(ErrorCode::io_error,
                   "cannot replace " + name + ": " + removed.message());
  }
  File file = open_private(path);
  if (file == nullptr) {
    const int error = errno;
    return failure(
        ErrorCode::io_error,
        "cannot write " + name + ": " +
            std::error_code(error, std::generic_category()).message());
  }
  // owns the file from here on; no other thread has the recorder before it
  // is the running one below, so its file needs no lock yet
  const auto recorder =
      std::make_shared<Recorder>(std::move(file), std::move(name), begin,
                                 std::move(serials), first_new_serial);
  const auto frame = encode_frame(start_message(told));
  if (!frame.has_value()) {
    return std::unexpected(frame.error());
  }
  if (std::fwrite(frame->data(), 1, frame->size(), recorder->file.get()) !=
          frame->size() ||
      std::fflush(recorder->file.get()) != 0) {
    return failure(ErrorCode::io_error, "cannot write " + recorder->path);
  }
  {
    const std::scoped_lock lock(recorder_lock());
    if (running_recorder() != nullptr) {
      return failure(ErrorCode::invalid_argument, "a recording is running");
    }
    running_recorder() = recorder;
    recorder_runs().store(true, std::memory_order_release);
    ngui::details::set_platform_event_observer(&recorder_observer());
  }
  // the windows' frames and scales as their first events
  for (const ngui::details::WindowEntry& window : windows) {
    (void)window.messenger.send_message(ngui::details::window_state_request);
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
    ngui::details::set_platform_event_observer(nullptr);
  }
  if (recorder == nullptr) {
    return {};
  }
  const std::scoped_lock lock(recorder->lock);
  if (recorder->file != nullptr && !close_file(recorder->file) &&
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
  if (const auto* window = dynamic_cast<const Window*>(&looper)) {
    event.window =
        window_number(*recorder, ngui::details::WindowAccess::serial(*window));
    if (event.window < 0) {
      return;
    }
    // its frame and scale first, if the request for them is still behind
    // this event in the window's queue
    if (claim_state(*recorder, event.window)) {
      write_state(*recorder, event.window, window->frame(),
                  ngui::details::WindowAccess::scale(*window));
    }
    event.popup = ngui::details::WindowAccess::popup_index(*window, target);
    event.masked = is_typing(message.what) &&
                   ngui::details::WindowAccess::masks_input(*window);
  }
  event.message = event.masked ? mask_typing(message) : message;
  write(*recorder, std::move(event));
}

void record_window_state(Window& window, const gfx::Rect& frame, float scale) {
  const std::shared_ptr<Recorder> recorder = current_recorder();
  if (recorder == nullptr) {
    return;
  }
  const std::int32_t number =
      window_number(*recorder, ngui::details::WindowAccess::serial(window));
  // told already before an event that came first
  if (number < 0 || !claim_state(*recorder, number)) {
    return;
  }
  write_state(*recorder, number, frame, scale);
}

bool is_typing(std::uint32_t what) {
  return what == msg_key_down || what == msg_key_up ||
         what == msg_input_method_event;
}

Message mask_typing(const Message& event) {
  Message masked(event);
  if (event.what == msg_key_down || event.what == msg_key_up) {
    const auto modifiers = modifiers_of(event);
    // A key down with Command is the one key with a character that no view
    // gets: the window keeps it for its shortcuts
    // (Window::handle_key_down()), so its character names a shortcut and
    // was not typed. Control and Option do not make a shortcut of a key:
    // the window gives such a key to the focus view, bytes and all, and
    // Option is how a Mac keyboard types "@" or "[". A key up is masked
    // even with Command: it may be the release of a character typed before
    // Command went down.
    if (event.what == msg_key_down && modifiers.has(Modifier::command)) {
      return masked;
    }
    bool character = false;
    bool control_key = false;
    const std::int32_t items = count(event, "bytes");
    for (std::int32_t i = 0; i < items; i++) {
      const std::string bytes(event.find_string("bytes", i).value_or(""));
      // by the bytes themselves, not by whether masking changes them: a
      // typed bullet is a character like any other
      if (has_character(bytes)) {
        character = true;
        (void)masked.replace_string("bytes", i, bullets(bytes));
      } else if (!bytes.empty()) {
        control_key = true;
      }
    }
    // The key code names the key as well as its character does, and a key
    // without bytes may be the release of one that typed. It stays only
    // with a key that types nothing on any layout: one whose bytes are
    // control characters (Backspace, an arrow, a function key), and the
    // Menu key, which has none; the window opens the context menu by these
    // codes.
    const bool types_nothing = (control_key && !character) ||
                               event.get_int32("key", 0) == keys::menu_key_code;
    if (!types_nothing && event.has_int32("key")) {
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

}  // namespace ngui::remote::details
