// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief SoundRecorder: what a program would have played, for tests.

#include <libngui/export_testkit.hpp>
#include <libngui/sound/sound.hpp>

#include <mutex>
#include <vector>

namespace ngui::test {

/// A player without a sound: it notes the cues. It is the program's player
/// (sound::Player::set_default()) while it exists; the one before it comes
/// back afterwards.
///
/// In a library built without sound it notes nothing
/// (sound::is_available()).
class LIBNGUI_TESTKIT_EXPORT SoundRecorder : public sound::Player {
 public:
  SoundRecorder();
  ~SoundRecorder() override;
  SoundRecorder(const SoundRecorder&) = delete;
  SoundRecorder& operator=(const SoundRecorder&) = delete;
  SoundRecorder(SoundRecorder&&) = delete;
  SoundRecorder& operator=(SoundRecorder&&) = delete;

  /// Notes \a cue.
  /// \param cue What a player would have played.
  void play(sound::Cue cue) override;
  /// Notes the call.
  void stop() override;

  /// The cues so far. Thread-safe (\ref threads).
  /// \return The cues in the order they were played.
  [[nodiscard]] std::vector<sound::Cue> cues() const;
  /// How often the sounds were ended (sound::set_enabled()). Thread-safe.
  /// \return The number of calls of stop().
  [[nodiscard]] int stops() const;

 private:
  mutable std::mutex lock_;
  std::vector<sound::Cue> cues_;
  int stops_ = 0;
  sound::Player* previous_;
};

}  // namespace ngui::test
