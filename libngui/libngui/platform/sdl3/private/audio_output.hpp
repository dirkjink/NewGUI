// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// Where the sounds go: the system's audio, mono, 16 bits, 48 kHz. Under Linux
// PulseAudio's simple interface, which PipeWire has too (pulse_output.cpp),
// elsewhere SDL (sdl_audio_output.cpp).

#include <cstdint>
#include <memory>
#include <span>

namespace ngui::platform::details {

inline constexpr int audio_rate = 48000;

/// A stream to the system's audio device. On one thread; every member may
/// wait, about as long as the samples last.
class AudioOutput {
 public:
  AudioOutput() = default;
  /// Closes the stream; what was not heard yet is lost.
  virtual ~AudioOutput() = default;
  AudioOutput(const AudioOutput&) = delete;
  AudioOutput& operator=(const AudioOutput&) = delete;
  AudioOutput(AudioOutput&&) = delete;
  AudioOutput& operator=(AudioOutput&&) = delete;

  /// Plays \a samples after what came before; false if the device is gone.
  [[nodiscard]] virtual bool write(std::span<const std::int16_t> samples) = 0;
  /// Waits until everything was heard.
  virtual void finish() = 0;
  /// Drops what was not heard yet.
  virtual void discard() = 0;
};

/// Prepares the system's audio, on the main thread; for the lifetime of a
/// player. release_system_audio() ends it, there too, after the last output is
/// gone.
void prepare_system_audio();
void release_system_audio();

/// Opens the system's audio, from any thread; may take long. nullptr if there
/// is none.
[[nodiscard]] std::unique_ptr<AudioOutput> open_system_audio();

}  // namespace ngui::platform::details
