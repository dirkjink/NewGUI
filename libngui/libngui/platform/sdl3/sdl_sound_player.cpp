// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl_sound_player.hpp>

#include <libngui/platform/sdl3/private/audio_output.hpp>
#include <libngui/platform/sdl3/private/sound_worker.hpp>
#include <libngui/sound/sound.hpp>

#include <memory>

namespace ngui::platform {

SdlSoundPlayer::SdlSoundPlayer() {
  details::prepare_system_audio();
  worker_ = std::make_unique<details::SoundWorker>();
}

SdlSoundPlayer::~SdlSoundPlayer() {
  if (sound::Player::get_default() == this) {
    sound::Player::set_default(nullptr);
  }
  // a thread that hangs in the system's audio still uses it
  if (worker_->end()) {
    details::release_system_audio();
  }
}

void SdlSoundPlayer::play(sound::Cue cue) { worker_->play(cue); }

void SdlSoundPlayer::stop() { worker_->stop(); }

void SdlSoundPlayer::set_volume(float volume) { worker_->set_volume(volume); }

}  // namespace ngui::platform
