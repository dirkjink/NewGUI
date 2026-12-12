/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>

namespace ngui::remote {

/*! A window of the application when the recording began. */
struct RecordedWindow {
  std::string title; /*!< Its title then. */
};

/*! The state of the application when a recording began (specification
    20.8): what a replay needs to begin alike. The windows' frames and scales
    are the first events of each window (msg_window_moved, msg_window_resized).
 */
struct RecordingStart {
  std::string signature; /*!< The application's signature. */
  std::string look;      /*!< The current look's id (LookRegistry). */
  std::vector<std::string> languages;
  /*!< The preferred languages (LocaleRoster); a
       replay does not change them. */
  std::vector<RecordedWindow> windows;
  /*!< The windows, in the order they were made; a
       replay finds as many. */
};

/*! An event of the platform as the application got it. */
struct RecordedEvent {
  Clock::Time time{}; /*!< When, by Clock::get_default(), since the
                           recording began. */
  std::int32_t window = -1;
  /*!< Its window: the windows of the start are 0 to n -
       1, the windows made later n, n + 1, ... in the
       order they were made; -1 the application. */
  std::int32_t popup = -1; /*!< The index of the window's open popup (a
                                menu) it went to, -1 for the window. */
  bool masked = false;
  /*!< Whether what it typed was masked (rule T5): its
       characters are bullets, its key code 0. */
  Message message; /*!< The event (msg_mouse_down, msg_key_down,
                         msg_window_resized, msg_quit_requested, ...). */
};

/*! A recording of an application's input (specification 20.8): the state
    at its start and the events of the platform since, with the times of
    Clock::get_default(). Application::start_recording() writes one;
    test::Driver::replay() plays it back headless with the virtual clock, so
    that a bug found in use becomes a regression test.

    The file is a sequence of frames, each a little-endian uint32 length and
    a flattened Message: the start ('NRCS') and then one per event ('NRCE').
    A recording ends where a frame is cut off (the application crashed
    while writing it); a damaged frame before that is bad_data. Typed text is
    in it, but never into password fields or views marked private
    (View::set_input_private(); rule T5).
*/
struct LIBNGUI_EXPORT Recording {
  RecordingStart start; /*!< The state at the start. */
  std::vector<RecordedEvent> events;
  /*!< The events, in the order they were dispatched. */

  static std::expected<Recording, Error> read(std::span<const std::byte> bytes);
  /*!< The recording in \a bytes: bad_data if it does not
       begin with a start frame or a whole frame is no
       part of a recording. */
  static std::expected<Recording, Error> load(
      const std::filesystem::path& path);
  /*!< read() of the file \a path; io_error if it cannot be
       read. */
  std::expected<std::vector<std::byte>, Error> write() const;
  /*!< Its frames, as read() takes them. */
  std::expected<void, Error> save(const std::filesystem::path& path) const;
  /*!< write() into the file \a path: into
       "\a path.part" first, which then replaces \a path, so
       that a save that fails (io_error) leaves an old file as
       it was. Only the user may read the file, as the one
       Application::start_recording() writes: what they typed
       is in it. */
};

}  // namespace ngui::remote
