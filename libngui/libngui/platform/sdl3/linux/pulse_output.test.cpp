// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The audio of Linux with a stand-in for libpulse-simple
// (tests/sdl3/fake_pulse.cpp), so without a sound server.

#include <libngui/platform/sdl3/linux/private/pulse_output.hpp>

#include <libngui/platform/sdl3/private/audio_output.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <dlfcn.h>

namespace {

using namespace ngui::platform::details;

// What the test asks the stand-in, which stays loaded.
struct FakePulse {
  void (*mode)(int) = nullptr;
  int (*streams)() = nullptr;
  std::size_t (*written)() = nullptr;
  int (*drained)() = nullptr;
  int (*flushed)() = nullptr;
  bool complete = false;

  FakePulse() {
    void* library = dlopen(LIBNGUI_TEST_FAKE_PULSE, RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return;
    }
    ngui::details::SymbolBinder bind(library);
    bind(mode, "fake_pulse_mode");
    bind(streams, "fake_pulse_streams");
    bind(written, "fake_pulse_written");
    bind(drained, "fake_pulse_drained");
    bind(flushed, "fake_pulse_flushed");
    complete = bind.complete();
  }
};

constexpr std::array<std::int16_t, 480> block{};

TEST(PulseOutputTest, TheSamplesReachTheServer) {
  // What is tested: A stream opened through the stand-in, which refuses all
  //   but mono with 16 bits and 48 kHz; two blocks of 480 samples written,
  //   then finish(), discard() and its end.
  // Success criteria: 1920 bytes arrive, the stream is drained once, flushed
  //   once and closed.
  // Why it matters: The functions are found by name and called through types
  //   written down here; a wrong one plays noise or crashes.
  //
  // Given
  const FakePulse pulse;
  ASSERT_TRUE(pulse.complete);
  pulse.mode(0);

  // When
  std::unique_ptr<AudioOutput> output =
      open_pulse_output(LIBNGUI_TEST_FAKE_PULSE);
  ASSERT_NE(output, nullptr);
  const bool first = output->write(block);
  const bool second = output->write(block);
  output->finish();
  output->discard();
  const int open = pulse.streams();
  output.reset();

  // Then
  EXPECT_TRUE(first);
  EXPECT_TRUE(second);
  EXPECT_EQ(pulse.written(), 1920U);
  EXPECT_EQ(pulse.drained(), 1);
  EXPECT_EQ(pulse.flushed(), 1);
  EXPECT_EQ(open, 1);
  EXPECT_EQ(pulse.streams(), 0);
}

TEST(PulseOutputTest, WithoutASoundServerThereIsNoOutput) {
  // What is tested: No library of that name; one that lacks a function; one
  //   that finds no server; and a server that is gone when something is
  //   written.
  // Success criteria: No output in the first three cases; write() says false
  //   in the last. Nothing is printed.
  // Why it matters: A system with ALSA only has to stay silent, without an
  //   error (ADR-163).
  //
  // Given
  const FakePulse pulse;
  ASSERT_TRUE(pulse.complete);
  testing::internal::CaptureStderr();

  // When
  const std::unique_ptr<AudioOutput> no_library =
      open_pulse_output("libngui-no-such-library.so.0");
  const std::unique_ptr<AudioOutput> incomplete =
      open_pulse_output(LIBNGUI_TEST_FAKE_PULSE_INCOMPLETE);
  pulse.mode(1);
  const std::unique_ptr<AudioOutput> no_server =
      open_pulse_output(LIBNGUI_TEST_FAKE_PULSE);
  pulse.mode(2);
  const std::unique_ptr<AudioOutput> gone =
      open_pulse_output(LIBNGUI_TEST_FAKE_PULSE);
  const bool written = gone != nullptr && gone->write(block);
  const std::string printed = testing::internal::GetCapturedStderr();

  // Then
  EXPECT_EQ(no_library, nullptr);
  EXPECT_EQ(incomplete, nullptr);
  EXPECT_EQ(no_server, nullptr);
  EXPECT_NE(gone, nullptr);
  EXPECT_FALSE(written);
  EXPECT_EQ(printed, "");
}

}  // namespace
