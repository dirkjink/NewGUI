// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The audio of Linux through libpulse-simple, which the systems with
// PulseAudio and those with PipeWire have; loaded with dlopen() (ADR-163).

#include <libngui/platform/sdl3/private/audio_output.hpp>

#include <memory>
#include <string>

namespace ngui::platform::details {

/// Opens the audio of the sound server through \a library, the path or name of
/// libpulse-simple; nullptr without the library, with one that lacks a
/// function, and without a server. A server that does not answer keeps it for
/// about 30 seconds. open_system_audio() with the system's library; another
/// for tests.
[[nodiscard]] std::unique_ptr<AudioOutput> open_pulse_output(
    const std::string& library);

}  // namespace ngui::platform::details
