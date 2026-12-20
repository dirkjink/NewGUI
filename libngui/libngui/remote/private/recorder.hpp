/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Record & Replay (specification 20.8): the recorder of the process, which
// the loopers hand the events of the platform (those PlatformEventMark
// marks) as they dispatch them, and the frames and the file of a recording.

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/remote/recording.hpp>

#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <memory>

namespace ngui {
class Handler;
class Looper;
class Window;
}  // namespace ngui

namespace ngui::remote::details {

// The 'what' of the frames.
inline constexpr std::uint32_t recording_start = four_char_code("NRCS");
inline constexpr std::uint32_t recorded_event = four_char_code("NRCE");
// Asks a window to record its frame and scale (as msg_window_moved and
// msg_window_resized) when a recording begins.
inline constexpr std::uint32_t window_state_request = four_char_code("_RWS");
// The version of the frames.
inline constexpr std::int32_t recording_format = 1;

// Begins recording into \a path with \a start, whose windows it replaces by
// the windows of the process as they are now, numbered from their serials
// (one reading of the window list gives both). invalid_argument while
// recording, io_error if the file cannot be written.
[[nodiscard]] std::expected<void, Error> start_recorder(
    const std::filesystem::path& path, const RecordingStart& start);
// Ends the recording and closes its file; the first error writing it met
// (io_error), nothing else having been written after it.
[[nodiscard]] std::expected<void, Error> stop_recorder();
bool is_recording();

// Records the platform's event \a message, which \a looper dispatches to
// \a target, on the looper's thread. Before the first event of a window of
// the start comes its frame and scale, if record_window_state() has not
// recorded them yet.
void record_platform_event(Looper& looper, const Handler* target,
                           const Message& message);
// Records the frame and scale of \a window as its events msg_window_moved and
// msg_window_resized, on its thread: once for each window of the start, as
// the first that the recording holds of it. A second call for the window
// records nothing, nor does one for a window made since the start.
void record_window_state(Window& window, const gfx::Rect& frame, float scale);

// \a event with what it types masked (rule T5). A key: each character of
// its "bytes" becomes a bullet and its key code 0, whatever modifiers are
// held; a key without bytes, down or up, loses its key code as well,
// unless it is of the two kinds that follow. Two kinds of key stay as they are,
// key code included, so that a replay performs the shortcuts and the editing: a
// key down with Command, which the window keeps for its shortcuts and gives to
// no view, and a key that types no character (its bytes are control characters:
// Backspace, arrows, Enter, function keys; or it is the Menu key). An input
// method's event: each character of "be:string" a bullet, "be:selection" moved
// to the same characters.
Message mask_typing(const Message& event);
// Whether \a what is an event that types (keys, input methods).
bool is_typing(std::uint32_t what);

// The frames of a recording.
Message start_message(const RecordingStart& start);
Message event_message(const RecordedEvent& event);

// Closes a C stream; close_file() closes one by hand to see whether the
// last bytes reached the file.
struct FileClose {
  void operator()(std::FILE* file) const {
    // a C stream: closed where it ends
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    (void)std::fclose(file);
  }
};
// An open C stream, closed when it ends.
using File = std::unique_ptr<std::FILE, FileClose>;

// Closes \a file, which then holds nothing.
// \return true if it was closed with every byte written; false if fclose()
// failed (with errno set) or \a file held nothing.
[[nodiscard]] inline bool close_file(File& file) {
  // a C stream: closed where it ends
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  return file != nullptr && std::fclose(file.release()) == 0;
}

// A new file only the user may read (it may hold what they typed), opened
// for writing; nullptr, with errno set, if it cannot be. It must not exist
// yet, nor a symbolic link of its name (POSIX makes the file in the same
// step, Windows after the check): a file that exists is never written, so
// nothing of it, its owner, mode or access list, carries over.
// - POSIX: created with mode 0600.
// - Windows: the file gets the access list of user_only_descriptor(); one
//   that cannot get it (a file system without access lists) is removed again
//   and not opened.
[[nodiscard]] File open_private(const std::filesystem::path& path);

#ifdef _WIN32
// A security descriptor whose access list grants only the user, all of it,
// and inherits nothing (SDDL "D:P(A;;FA;;;<the user's SID>)"); LocalFree()
// it. A PSECURITY_DESCRIPTOR, which is a void*: so this header needs no
// <windows.h>. The file of a recording gets it and the token file of remote
// control (write_token()): each protects itself wherever it lies.
[[nodiscard]] std::expected<void*, Error> user_only_descriptor();
#endif

}  // namespace ngui::remote::details
