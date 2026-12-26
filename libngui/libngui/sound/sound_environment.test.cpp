// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// A program of its own: NGUI_SOUND is read once, at the first use.

#include "support/scoped_environment.hpp"
#include <libngui/sound/sound.hpp>
#include <libngui/test/sound_recorder.hpp>

#include <gtest/gtest.h>

namespace {

using namespace ngui;

TEST(SoundEnvironmentTest, TheVariableKeepsTheProgramSilent) {
  // What is tested: NGUI_SOUND=off before the first use of a sound, then
  //   set_enabled(true) and play().
  // Success criteria: The sounds stay switched off and nothing is played.
  // Why it matters: The user of a program that has no setting of its own can
  //   still have silence, whatever the program calls (ADR-163).
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  const test::ScopedEnvironment variable("NGUI_SOUND", "off");
  const test::SoundRecorder heard;

  // When
  sound::set_enabled(true);
  sound::play(sound::Cue::notice);

  // Then
  EXPECT_FALSE(sound::is_enabled());
  EXPECT_TRUE(heard.cues().empty());
}

}  // namespace
