/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Record & Replay (specification 20.8): the recorder of the process, which
// the loopers hand the events of the platform (PlatformEvent.h) as they
// dispatch them, and the frames of a recording.

#include <cstdint>
#include <expected>
#include <filesystem>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/remote/recording.hpp>

namespace ngui {
class BHandler;
class BLooper;
class BWindow;
}  // namespace ngui

namespace ngui::remote::details {

// The 'what' of the frames.
inline constexpr std::uint32_t recording_start = FourCharCode("NRCS");
inline constexpr std::uint32_t recorded_event = FourCharCode("NRCE");
// Asks a window to record its frame and scale (as kWindowMoved and
// kWindowResized) when a recording begins.
inline constexpr std::uint32_t window_state_request = FourCharCode("_RWS");
// The version of the frames.
inline constexpr std::int32_t recording_format = 1;

// Begins recording into \a path with \a start; the windows are numbered
// from their serials now. InvalidArgument while recording, IoError if the
// file cannot be written.
std::expected<void, Error> start_recorder(const std::filesystem::path& path,
                                          const RecordingStart& start);
// Ends the recording and closes its file; the first error writing it met
// (IoError), nothing else having been written after it.
std::expected<void, Error> stop_recorder();
bool is_recording();

// Records the platform's event \a message, which \a looper dispatches to
// \a target, on the looper's thread.
void record_platform_event(BLooper& looper, const BHandler* target,
                           const BMessage& message);
// Records the frame and scale of \a window as its events kWindowMoved and
// kWindowResized, on its thread.
void record_window_state(BWindow& window, const gfx::Rect& frame, float scale);

// \a event with what it types masked (rule T5): each character of "bytes"
// or of an input method's "be:string" a bullet, the key code 0; keys with
// Command, Control or Option (shortcuts) and keys that type no character
// (Backspace, arrows, Enter) stay.
BMessage mask_typing(const BMessage& event);
// Whether \a what is an event that types (keys, input methods).
bool is_typing(std::uint32_t what);

// The frames of a recording.
BMessage start_message(const RecordingStart& start);
BMessage event_message(const RecordedEvent& event);

}  // namespace ngui::remote::details
