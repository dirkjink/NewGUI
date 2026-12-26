// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The thread that plays the sounds (ADR-163): it mixes the cues and writes them
// to the audio device, whose calls may wait. Without SDL, so that the tests put
// their own device in.

#include <libngui/platform/sdl3/private/audio_output.hpp>
#include <libngui/platform/sdl3/private/system_sound_setting.hpp>
#include <libngui/sound/sound.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <thread>

namespace ngui::platform::details {

/// What the worker needs of the system; called on its thread.
struct SoundSystem {
  std::function<std::unique_ptr<AudioOutput>()> open = open_system_audio;
  std::function<std::unique_ptr<SystemSoundSetting>()> setting =
      create_system_sound_setting;
  /// How long after a failure the device is not tried again.
  std::chrono::milliseconds retry_after{5000};
  /// How long the device stays open with nothing to play.
  std::chrono::milliseconds close_after{3000};
};

/// Plays cues on a thread of its own. The members are thread-safe and return
/// at once.
class SoundWorker {
 public:
  explicit SoundWorker(SoundSystem system = {});
  /// Ends the thread. It waits for it only briefly: a device that hangs keeps
  /// the thread, which then ends by itself and touches nothing of the worker.
  ~SoundWorker();
  SoundWorker(const SoundWorker&) = delete;
  SoundWorker& operator=(const SoundWorker&) = delete;
  SoundWorker(SoundWorker&&) = delete;
  SoundWorker& operator=(SoundWorker&&) = delete;

  void play(sound::Cue cue);
  void stop();
  void set_volume(float volume);
  /// Ends the thread as the destructor does; whether it has ended.
  bool end();

 private:
  struct Shared;

  // shared with the thread, which may outlive the worker
  std::shared_ptr<Shared> shared_;
  std::thread thread_;
};

}  // namespace ngui::platform::details
