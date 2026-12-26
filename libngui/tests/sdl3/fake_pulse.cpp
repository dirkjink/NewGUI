// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// A stand-in for libpulse-simple that PulseOutputTest loads instead of the
// system's: one stream, whose bytes the test reads back with
// fake_pulse_written(). fake_pulse_mode() makes it misbehave: 1 finds no
// server, 2 refuses what is written. Compiled a second time with
// FAKE_PULSE_INCOMPLETE it lacks pa_simple_drain().

#include <cstddef>
#include <cstdint>

namespace {

struct Spec {
  int format;
  std::uint32_t rate;
  std::uint8_t channels;
};

struct State {
  int mode = 0;
  int streams = 0;
  std::size_t written = 0;
  int drained = 0;
  int flushed = 0;
};

State& state() {
  static State value;
  return value;
}

}  // namespace

extern "C" {

void fake_pulse_mode(int mode) {
  state() = {};
  state().mode = mode;
}
int fake_pulse_streams() { return state().streams; }
std::size_t fake_pulse_written() { return state().written; }
int fake_pulse_drained() { return state().drained; }
int fake_pulse_flushed() { return state().flushed; }

// The signature of pulse/simple.h; the stream is the state.
void* pa_simple_new(const char* server, const char* name, int direction,
                    const char* device, const char* stream_name,
                    const Spec* spec, const void* /*channel_map*/,
                    const void* /*attributes*/, int* /*error*/) {
  const bool as_expected = server == nullptr && device == nullptr &&
                           name != nullptr && stream_name != nullptr &&
                           direction == 1 && spec->format == 3 &&
                           spec->rate == 48000 && spec->channels == 1;
  if (state().mode == 1 || !as_expected) {
    return nullptr;
  }
  state().streams++;
  return &state();
}

void pa_simple_free(void* /*stream*/) { state().streams--; }

int pa_simple_write(void* /*stream*/, const void* /*data*/, std::size_t bytes,
                    int* /*error*/) {
  if (state().mode == 2) {
    return -1;
  }
  state().written += bytes;
  return 0;
}

#ifndef FAKE_PULSE_INCOMPLETE
int pa_simple_drain(void* /*stream*/, int* /*error*/) {
  state().drained++;
  return 0;
}
#endif

int pa_simple_flush(void* /*stream*/, int* /*error*/) {
  state().flushed++;
  return 0;
}

}  // extern "C"
