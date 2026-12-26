// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The player of a library built without sound (LIBNGUI_WITH_SOUND=OFF,
// ADR-163), in place of sdl_sound_player.cpp: no thread, no sounds, and no
// audio library is loaded.

#include <libngui/platform/sdl3/private/sound_worker.hpp>
#include <libngui/platform/sdl_sound_player.hpp>
#include <libngui/sound/sound.hpp>

namespace ngui::platform {

namespace details {

struct SoundWorker::Shared {};

SoundWorker::~SoundWorker() = default;

}  // namespace details

SdlSoundPlayer::SdlSoundPlayer() = default;

SdlSoundPlayer::~SdlSoundPlayer() = default;

void SdlSoundPlayer::play(sound::Cue /*cue*/) {}

void SdlSoundPlayer::stop() {}

void SdlSoundPlayer::set_volume(float /*volume*/) {}

}  // namespace ngui::platform
