// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief SdlSoundPlayer: the player that makes the interface sounds heard.

#include <libngui/sound/sound.hpp>

#include <memory>

namespace ngui::platform::details {
class SoundWorker;
}  // namespace ngui::platform::details

namespace ngui::platform {

/// Plays NewGUI's own six sounds for the cues of ngui::sound (ADR-163); part of
/// the library ngui_sdl3. A program makes one in main() and installs it:
/// \code
/// platform::SdlSoundPlayer player;
/// sound::Player::set_default(&player);
/// \endcode
///
/// Under Linux it plays through PulseAudio or PipeWire, whose library it loads
/// at run time, elsewhere through SDL. Without an audio device or server, or
/// when the user switched the interface sounds of the system off, it stays
/// silent; that is no error and nothing waits for it. A sound that cannot
/// begin within half a second is left out.
///
/// In a library built without sound (sound::is_available()) it does nothing.
///
/// Threads (\ref threads): made and destroyed on the main thread, as SDL
/// wants it; the other members are thread-safe.
class SdlSoundPlayer final : public sound::Player {
 public:
  SdlSoundPlayer();
  /// Ends what is being played, and takes itself out if it is
  /// sound::Player::get_default().
  ~SdlSoundPlayer() override;
  SdlSoundPlayer(const SdlSoundPlayer&) = delete;
  SdlSoundPlayer& operator=(const SdlSoundPlayer&) = delete;
  SdlSoundPlayer(SdlSoundPlayer&&) = delete;
  SdlSoundPlayer& operator=(SdlSoundPlayer&&) = delete;

  /// Begins to play \a cue, beside what is being played.
  /// \param cue What to play.
  void play(sound::Cue cue) override;
  /// Ends what is being played.
  void stop() override;

  /// The volume of all sounds, 1 at first.
  /// \param volume From 0, silent, to 1, as recorded; clamped to that.
  void set_volume(float volume);

 private:
  std::unique_ptr<details::SoundWorker> worker_;
};

}  // namespace ngui::platform
