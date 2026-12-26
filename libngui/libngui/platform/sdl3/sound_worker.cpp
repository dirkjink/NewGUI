// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/private/sound_worker.hpp>

#include <libngui/platform/sdl3/private/audio_output.hpp>
#include <libngui/platform/sdl3/private/embedded_sounds.hpp>
#include <libngui/platform/sdl3/private/system_sound_setting.hpp>
#include <libngui/private/foundation/start_thread.hpp>
#include <libngui/sound/sound.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::platform::details {

namespace {

using namespace std::chrono_literals;
using SteadyClock = std::chrono::steady_clock;

// what is mixed and written at a time: 10 ms
constexpr std::size_t block_size = audio_rate / 100;
// A cue that waited longer is not played any more: a sound that comes late
// belongs to nothing.
constexpr auto latest_begin = 500ms;
// how long the end of the worker waits for its thread
constexpr auto end_timeout = 300ms;
// the header of the WAV files make_sounds.py writes; the samples follow
constexpr std::size_t wav_header_size = 44;

// The samples of \a cue, two bytes each, the low one first.
std::span<const unsigned char> samples_of(sound::Cue cue) {
  std::span<const unsigned char> file;
  switch (cue) {
    case sound::Cue::notice:
      file = sound_notice();
      break;
    case sound::Cue::warning:
      file = sound_warning();
      break;
    case sound::Cue::error:
      file = sound_error();
      break;
    case sound::Cue::done:
      file = sound_done();
      break;
    case sound::Cue::removed:
      file = sound_removed();
      break;
    case sound::Cue::limit:
      file = sound_limit();
      break;
  }
  return file.size() > wav_header_size ? file.subspan(wav_header_size)
                                       : std::span<const unsigned char>();
}

int sample_at(std::span<const unsigned char> samples, std::size_t index) {
  const auto low = static_cast<std::uint16_t>(samples[index * 2]);
  const auto high = static_cast<std::uint16_t>(samples[(index * 2) + 1]);
  return static_cast<std::int16_t>(
      static_cast<std::uint16_t>(low | static_cast<unsigned>(high << 8U)));
}

struct Request {
  sound::Cue cue;
  SteadyClock::time_point asked;
};

// The sounds being played, each with the samples it has left.
class Mixer {
 public:
  void add(sound::Cue cue) { voices_.push_back(samples_of(cue)); }
  void clear() { voices_.clear(); }
  [[nodiscard]] bool empty() const { return voices_.empty(); }

  // The next block of all sounds together, times \a volume; silence behind
  // the end of the last one.
  std::array<std::int16_t, block_size> next(float volume) {
    std::array<int, block_size> sum{};
    for (std::span<const unsigned char>& voice : voices_) {
      const std::size_t count = std::min(voice.size() / 2, block_size);
      for (std::size_t i = 0; i < count; ++i) {
        sum.at(i) += sample_at(voice, i);
      }
      voice = voice.subspan(count * 2);
    }
    std::erase_if(voices_, [](std::span<const unsigned char> voice) {
      return voice.size() < 2;
    });
    std::array<std::int16_t, block_size> block{};
    for (std::size_t i = 0; i < block_size; ++i) {
      const float value = static_cast<float>(sum.at(i)) * volume;
      block.at(i) = static_cast<std::int16_t>(
          std::lround(std::clamp(value, -32768.0F, 32767.0F)));
    }
    return block;
  }

 private:
  std::vector<std::span<const unsigned char>> voices_;
};

}  // namespace

// What the worker and its thread share.
struct SoundWorker::Shared {
  explicit Shared(SoundSystem from) : system(std::move(from)) {}

  // the thread's work
  void run();

  const SoundSystem system;
  std::mutex lock;
  std::condition_variable changed;
  // under the lock
  std::vector<Request> requests;
  float volume = 1;
  bool stop = false;
  bool ending = false;
  bool ended = false;

 private:
  // What the worker was told since the last time; false at its end. Waits for
  // it while nothing plays, and closes \a output when that takes long.
  bool next(std::unique_ptr<AudioOutput>& output, Mixer& mixer,
            std::vector<Request>& asked, float& now_volume);
  // The device for what \a mixer has to play, opened if it is not yet;
  // nullptr if there is none, and \a mixer is empty then.
  void open(std::unique_ptr<AudioOutput>& output, Mixer& mixer);
  void failed(std::unique_ptr<AudioOutput>& output, Mixer& mixer);

  // the thread's own
  SteadyClock::time_point next_try_;
};

bool SoundWorker::Shared::next(std::unique_ptr<AudioOutput>& output,
                               Mixer& mixer, std::vector<Request>& asked,
                               float& now_volume) {
  std::unique_lock guard(lock);
  const auto told = [this] { return ending || stop || !requests.empty(); };
  if (mixer.empty()) {
    if (output != nullptr &&
        !changed.wait_for(guard, system.close_after, told)) {
      guard.unlock();
      output.reset();
      guard.lock();
    }
    changed.wait(guard, told);
  }
  if (ending) {
    return false;
  }
  const bool stopped = std::exchange(stop, false);
  asked = std::exchange(requests, {});
  now_volume = volume;
  guard.unlock();
  if (stopped) {
    mixer.clear();
    if (output != nullptr) {
      output->discard();
    }
  }
  return true;
}

void SoundWorker::Shared::failed(std::unique_ptr<AudioOutput>& output,
                                 Mixer& mixer) {
  output.reset();
  mixer.clear();
  next_try_ = SteadyClock::now() + system.retry_after;
}

void SoundWorker::Shared::open(std::unique_ptr<AudioOutput>& output,
                               Mixer& mixer) {
  if (output != nullptr || mixer.empty()) {
    return;
  }
  const SteadyClock::time_point begin = SteadyClock::now();
  if (begin < next_try_) {
    mixer.clear();
    return;
  }
  output = system.open();
  if (output == nullptr) {
    failed(output, mixer);
  } else if (SteadyClock::now() - begin > latest_begin) {
    mixer.clear();
  }
}

void SoundWorker::Shared::run() {
  const std::unique_ptr<SystemSoundSetting> setting = system.setting();
  if (setting != nullptr) {
    // The first question may start a service of the system: before the first
    // sound, not with it.
    (void)setting->is_on();
  }
  std::unique_ptr<AudioOutput> output;
  Mixer mixer;
  std::vector<Request> asked;
  float now_volume = 1;
  while (next(output, mixer, asked, now_volume)) {
    if (!asked.empty() && (setting == nullptr || setting->is_on())) {
      for (const Request& request : asked) {
        if (SteadyClock::now() - request.asked <= latest_begin) {
          mixer.add(request.cue);
        }
      }
    }
    open(output, mixer);
    if (mixer.empty()) {
      continue;
    }
    if (!output->write(mixer.next(now_volume))) {
      failed(output, mixer);
    } else if (mixer.empty()) {
      output->finish();
    }
  }
}

SoundWorker::SoundWorker(SoundSystem system)
    : shared_(std::make_shared<Shared>(std::move(system))) {
  // The system may refuse a thread: then there is no sound, which is no error
  // (ADR-163).
  try {
    thread_ = ngui::details::start_thread([shared = shared_] {
      shared->run();
      const std::scoped_lock guard(shared->lock);
      shared->ended = true;
      shared->changed.notify_all();
    });
  } catch (const std::system_error&) {
    thread_ = std::thread();
  }
}

SoundWorker::~SoundWorker() { (void)end(); }

bool SoundWorker::end() {
  if (!thread_.joinable()) {
    return true;
  }
  bool ended = false;
  {
    std::unique_lock guard(shared_->lock);
    shared_->ending = true;
    shared_->changed.notify_all();
    ended = shared_->changed.wait_for(guard, end_timeout,
                                      [this] { return shared_->ended; });
  }
  if (ended) {
    thread_.join();
  } else {
    thread_.detach();
  }
  return ended;
}

void SoundWorker::play(sound::Cue cue) {
  if (!thread_.joinable()) {
    return;
  }
  const std::scoped_lock guard(shared_->lock);
  // a device that hangs does not collect them
  std::erase_if(shared_->requests, [](const Request& request) {
    return SteadyClock::now() - request.asked > latest_begin;
  });
  shared_->requests.push_back({.cue = cue, .asked = SteadyClock::now()});
  shared_->changed.notify_all();
}

void SoundWorker::stop() {
  const std::scoped_lock guard(shared_->lock);
  shared_->requests.clear();
  shared_->stop = true;
  shared_->changed.notify_all();
}

void SoundWorker::set_volume(float volume) {
  const std::scoped_lock guard(shared_->lock);
  // written so that a value that is no number is silent
  shared_->volume = volume > 0 ? std::min(volume, 1.0F) : 0.0F;
}

}  // namespace ngui::platform::details
