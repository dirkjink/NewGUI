// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/test/sound_recorder.hpp>

#include <libngui/sound/sound.hpp>

#include <mutex>
#include <vector>

namespace ngui::test {

SoundRecorder::SoundRecorder() : previous_(sound::Player::get_default()) {
  sound::Player::set_default(this);
}

SoundRecorder::~SoundRecorder() { sound::Player::set_default(previous_); }

void SoundRecorder::play(sound::Cue cue) {
  const std::scoped_lock lock(lock_);
  cues_.push_back(cue);
}

void SoundRecorder::stop() {
  const std::scoped_lock lock(lock_);
  stops_++;
}

std::vector<sound::Cue> SoundRecorder::cues() const {
  const std::scoped_lock lock(lock_);
  return cues_;
}

int SoundRecorder::stops() const {
  const std::scoped_lock lock(lock_);
  return stops_;
}

}  // namespace ngui::test
