// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The audio of Windows and macOS through SDL.

#include <libngui/platform/sdl3/private/audio_output.hpp>

#include <SDL3/SDL.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <thread>
#include <utility>

namespace ngui::platform::details {

namespace {

using namespace std::chrono_literals;

// how much may wait in SDL's queue: 30 ms
constexpr int most_queued =
    audio_rate / 1000 * 30 * static_cast<int>(sizeof(std::int16_t));

class SdlAudioOutput final : public AudioOutput {
 public:
  explicit SdlAudioOutput(SDL_AudioStream* stream) : stream_(stream) {}
  ~SdlAudioOutput() override { SDL_DestroyAudioStream(stream_); }
  SdlAudioOutput(const SdlAudioOutput&) = delete;
  SdlAudioOutput& operator=(const SdlAudioOutput&) = delete;
  SdlAudioOutput(SdlAudioOutput&&) = delete;
  SdlAudioOutput& operator=(SdlAudioOutput&&) = delete;

  bool write(std::span<const std::int16_t> samples) override {
    return SDL_PutAudioStreamData(stream_, samples.data(),
                                  static_cast<int>(samples.size_bytes())) &&
           wait_for(most_queued);
  }

  void finish() override {
    (void)SDL_FlushAudioStream(stream_);
    (void)wait_for(0);
  }

  void discard() override { (void)SDL_ClearAudioStream(stream_); }

 private:
  // Waits until at most \a bytes are queued; false if the device takes
  // nothing for a second.
  bool wait_for(int bytes) {
    for (int tries = 0; tries < 500; ++tries) {
      const int queued = SDL_GetAudioStreamQueued(stream_);
      if (queued < 0) {
        return false;
      }
      if (queued <= bytes) {
        return true;
      }
      std::this_thread::sleep_for(2ms);
    }
    return false;
  }

  SDL_AudioStream* stream_;
};

}  // namespace

// Without audio open_system_audio() finds no device.
void prepare_system_audio() { (void)SDL_InitSubSystem(SDL_INIT_AUDIO); }

void release_system_audio() { SDL_QuitSubSystem(SDL_INIT_AUDIO); }

std::unique_ptr<AudioOutput> open_system_audio() {
  const SDL_AudioSpec spec{
      .format = SDL_AUDIO_S16, .channels = 1, .freq = audio_rate};
  SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (stream == nullptr) {
    return nullptr;
  }
  auto output = std::make_unique<SdlAudioOutput>(stream);
  // SDL opens it paused
  return SDL_ResumeAudioStreamDevice(stream) ? std::move(output) : nullptr;
}

}  // namespace ngui::platform::details
