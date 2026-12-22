/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Recording: what an application did, recorded to be replayed in tests.

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export_remote.hpp>
#include <libngui/message.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace ngui::remote {

/// A window of the application when the recording began.
struct RecordedWindow {
  std::string title;  ///< Its title then.
};

/// The state of the application when a recording began (specification 20.8):
/// what a replay needs to begin alike. The windows' frames and scales are the
/// first events of each window (msg_window_moved, msg_window_resized).
struct RecordingStart {
  std::string signature;  ///< The application's signature.
  std::string look;       ///< The current look's id (LookRegistry).
  /// The preferred languages (LocaleRoster); a replay does not change them.
  std::vector<std::string> languages;
  /// The windows, in the order they were made; a replay finds as many.
  std::vector<RecordedWindow> windows;
};

/// An event of the platform as the application got it.
struct RecordedEvent {
  /// When, by Clock::get_default(), since the recording began.
  Clock::Time time{};
  /// Its window: the windows of the start are 0 to n - 1, the windows made
  /// later n, n + 1, ... in the order they were made; -1 the application.
  std::int32_t window = -1;
  /// The index of the window's open popup (a menu) it went to, -1 for the
  /// window.
  std::int32_t popup = -1;
  /// Whether it is a key or an input method's event that went to a password
  /// field or a view marked private (rule T5). The characters it typed are
  /// bullets then and its key code is 0, whatever modifier keys were held. A
  /// key that types nothing on any layout is as it was, key code included: a
  /// key down with Command (a shortcut, which no view gets), a key whose bytes
  /// are control characters (Backspace, an arrow, Enter, a function key) and
  /// the Menu key. Any other key without bytes (a modifier pressed alone, a
  /// dead key), down or up, loses its key code as well, since it may be the
  /// release of one that typed.
  bool masked = false;
  /// The event (msg_mouse_down, msg_key_down, msg_window_resized,
  /// msg_quit_requested, ...).
  Message message;
};

/// A recording of an application's input (specification 20.8): the state at its
/// start and the events of the platform since, with the times of
/// Clock::get_default(). Application::start_recording() writes one;
/// test::Driver::replay() plays it back headless with the virtual clock, so
/// that a bug found in use becomes a regression test.
///
/// The file is a sequence of frames, each a little-endian uint32 length and a
/// flattened Message: the start ('NRCS') and then one per event ('NRCE'). A
/// recording ends where a frame is cut off (the application crashed while
/// writing it); a damaged frame before that is bad_data. Typed text is in it,
/// but never into password fields or views marked private
/// (View::set_input_private(); rule T5).
struct LIBNGUI_REMOTE_EXPORT Recording {
  RecordingStart start;  ///< The state at the start.
  /// The events, in the order they were dispatched. The windows dispatch on
  /// their own threads: events of several windows are in the order in which
  /// the recording took them. In what Application::start_recording() writes,
  /// that is the order of their times, and a time is never earlier than the
  /// one before it. read() and load() take the times as they are and check no
  /// order: a file of another writer, or one that NewGUI 0.1.0 recorded with
  /// several windows, may hold times that go back.
  std::vector<RecordedEvent> events;

  /// The recording in \a bytes: bad_data if it does not begin with a start
  /// frame or a whole frame is no part of a recording.
  /// \param bytes The frames of a recording, as write() gives them or a
  /// recording file holds; a frame cut off at the end ends the recording.
  /// \return The recording, the times of its events as they are in the frames
  /// (see #events); ErrorCode::bad_data if the start frame is missing or of
  /// another format, or a whole frame is too large, damaged or no event.
  [[nodiscard]] static std::expected<Recording, Error> read(
      std::span<const std::byte> bytes);
  /// read() of the file \a path; io_error if it cannot be read, is no
  /// regular file (a directory, a device, a FIFO) or holds more than 1 GiB.
  /// \param path The recording file to read.
  /// \return The recording; ErrorCode::io_error if the file cannot be read, is
  /// no regular file or holds more than 1 GiB, otherwise the errors of read().
  [[nodiscard]] static std::expected<Recording, Error> load(
      const std::filesystem::path& path);
  /// Its frames, as read() takes them.
  /// \return The bytes of the recording: the start frame, then one frame per
  /// event; an error if a message cannot be flattened or is too large for a
  /// frame.
  [[nodiscard]] std::expected<std::vector<std::byte>, Error> write() const;
  /// write() into the file \a path: into "\a path.part" first, which then
  /// replaces \a path, so that a save that fails (io_error) leaves an old file
  /// as it was. Only the user may read the file, as the one
  /// Application::start_recording() writes: what they typed is in it. The file
  /// is a new one that protects itself wherever it lies: it has mode 0600, on
  /// Windows an access list that grants only the user and takes nothing from
  /// the directory. An old file's mode or access list is not kept.
  /// \param path The file to write; replaced if it exists, readable only by the
  /// user.
  /// \return Nothing on success; ErrorCode::io_error if the file cannot be
  /// written or replaced, or on Windows cannot be given its access list (a file
  /// system without access lists); \a path is then unchanged. Otherwise the
  /// errors of write().
  [[nodiscard]] std::expected<void, Error> save(
      const std::filesystem::path& path) const;
};

}  // namespace ngui::remote
