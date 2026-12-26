// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The thread that plays the sounds, with audio devices of the test's own: they
// note the samples and do not wait.

#include <libngui/platform/sdl3/private/sound_worker.hpp>

#include <libngui/platform/sdl3/private/audio_output.hpp>
#include <libngui/platform/sdl3/private/system_sound_setting.hpp>
#include <libngui/platform/sdl_sound_player.hpp>
#include <libngui/sound/sound.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform::details;
using namespace std::chrono_literals;
using sound::Cue;
using Samples = std::vector<std::int16_t>;

// Waits until \a condition holds; false after 5 s.
bool wait_until(const std::function<bool()>& condition) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!condition() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(1ms);
  }
  return condition();
}

// The audio of a system: what was written, and how it behaves. Shared with the
// worker's thread.
struct FakeAudio {
  std::mutex lock;
  std::condition_variable changed;
  Samples written;
  int finished = 0;
  int discarded = 0;
  bool hold = false;  // write() waits, as a device whose buffer is full
  std::atomic<int> opened = 0;
  std::atomic<bool> refuse = false;  // no device
  std::atomic<bool> gone = false;    // a device that takes nothing
  std::atomic<bool> on = true;       // the system's setting

  Samples samples() {
    const std::scoped_lock guard(lock);
    return written;
  }
  int finishes() {
    const std::scoped_lock guard(lock);
    return finished;
  }
  int discards() {
    const std::scoped_lock guard(lock);
    return discarded;
  }
  void set_hold(bool wait) {
    const std::scoped_lock guard(lock);
    hold = wait;
    changed.notify_all();
  }
};

class FakeOutput : public AudioOutput {
 public:
  explicit FakeOutput(std::shared_ptr<FakeAudio> audio)
      : audio_(std::move(audio)) {}
  bool write(std::span<const std::int16_t> samples) override {
    if (audio_->gone) {
      return false;
    }
    std::unique_lock guard(audio_->lock);
    audio_->written.insert(audio_->written.end(), samples.begin(),
                           samples.end());
    audio_->changed.wait_for(guard, 5s, [this] { return !audio_->hold; });
    return true;
  }
  void finish() override {
    const std::scoped_lock guard(audio_->lock);
    audio_->finished++;
  }
  void discard() override {
    const std::scoped_lock guard(audio_->lock);
    audio_->discarded++;
  }

 private:
  std::shared_ptr<FakeAudio> audio_;
};

class FakeSetting : public SystemSoundSetting {
 public:
  explicit FakeSetting(std::shared_ptr<FakeAudio> audio)
      : audio_(std::move(audio)) {}
  bool is_on() override { return audio_->on; }

 private:
  std::shared_ptr<FakeAudio> audio_;
};

SoundSystem system_with(const std::shared_ptr<FakeAudio>& audio) {
  return {.open = [audio] -> std::unique_ptr<AudioOutput> {
            audio->opened++;
            return audio->refuse ? nullptr
                                 : std::make_unique<FakeOutput>(audio);
          },
          .setting = [audio] { return std::make_unique<FakeSetting>(audio); },
          .retry_after = 200ms};
}

int loudest(const Samples& samples) {
  int most = 0;
  for (const std::int16_t sample : samples) {
    most = std::max(most, std::abs(static_cast<int>(sample)));
  }
  return most;
}

// The samples a worker plays for \a cues at \a volume, begun together.
Samples played(const std::vector<Cue>& cues, float volume = 1) {
  const auto audio = std::make_shared<FakeAudio>();
  SoundWorker worker(system_with(audio));
  worker.set_volume(volume);
  audio->set_hold(true);
  for (const Cue cue : cues) {
    worker.play(cue);
  }
  audio->set_hold(false);
  EXPECT_TRUE(wait_until([&audio] { return audio->finishes() > 0; }));
  return audio->samples();
}

TEST(SoundWorkerTest, EachCueHasASoundOfItsOwn) {
  // What is tested: The samples the worker writes for each of the six cues.
  // Success criteria: Each sound lasts 0.05 to 1 second, is loud enough to
  //   hear and not at the limit of 16 bits, and ends in silence; no two are
  //   the same.
  // Why it matters: The sounds are files embedded at build time and read
  //   without a decoder; a wrong header or byte order would be noise, and a
  //   sound that ends abruptly clicks.
  //
  // Given
  const std::vector<Cue> cues = {Cue::notice, Cue::warning, Cue::error,
                                 Cue::done,   Cue::removed, Cue::limit};

  // When
  std::vector<Samples> sounds;
  sounds.reserve(cues.size());
  for (const Cue cue : cues) {
    sounds.push_back(played({cue}));
  }

  // Then
  for (std::size_t i = 0; i < sounds.size(); i++) {
    const Samples& samples = sounds.at(i);
    EXPECT_GE(samples.size(), 2400U) << i;
    EXPECT_LE(samples.size(), 48000U) << i;
    EXPECT_GE(loudest(samples), 8000) << i;
    EXPECT_LE(loudest(samples), 17000) << i;
    EXPECT_LE(std::abs(static_cast<int>(samples.back())), 50) << i;
    for (std::size_t other = 0; other < i; other++) {
      EXPECT_NE(samples, sounds.at(other)) << i << " and " << other;
    }
  }
}

TEST(SoundWorkerTest, SoundsAreMixedAndFollowTheVolume) {
  // What is tested: One sound at the volumes 1, 0.5, 0 and -1; and the short
  //   limit while notice plays.
  // Success criteria: Half the volume is half as loud, 0 and less is silent;
  //   both sounds together last as long as notice alone and differ from it.
  // Why it matters: A second sound neither cuts the first nor waits for it.
  //
  // When
  const Samples full = played({Cue::notice});
  const Samples half = played({Cue::notice}, 0.5F);
  const Samples none = played({Cue::notice}, 0);
  const Samples negative = played({Cue::notice}, -1);
  const auto audio = std::make_shared<FakeAudio>();
  Samples both;
  {
    SoundWorker worker(system_with(audio));
    audio->set_hold(true);
    worker.play(Cue::notice);
    const bool begun =
        wait_until([&audio] { return !audio->samples().empty(); });
    worker.play(Cue::limit);
    audio->set_hold(false);
    EXPECT_TRUE(begun);
    EXPECT_TRUE(wait_until([&audio] { return audio->finishes() > 0; }));
    both = audio->samples();
  }

  // Then
  EXPECT_NEAR(loudest(half), loudest(full) / 2.0, 1);
  EXPECT_EQ(loudest(none), 0);
  EXPECT_EQ(loudest(negative), 0);
  EXPECT_EQ(both.size(), full.size());
  EXPECT_NE(both, full);
}

TEST(SoundWorkerTest, StopEndsWhatPlays) {
  // What is tested: stop() while notice plays, then limit.
  // Success criteria: The device drops what it has, the rest of notice is not
  //   written, and limit plays as usual.
  // Why it matters: sound::set_enabled(false) promises silence at once.
  //
  // Given
  const auto audio = std::make_shared<FakeAudio>();
  SoundWorker worker(system_with(audio));
  const std::size_t limit = played({Cue::limit}).size();

  // When
  audio->set_hold(true);
  worker.play(Cue::notice);
  const bool begun = wait_until([&audio] { return !audio->samples().empty(); });
  worker.stop();
  audio->set_hold(false);
  const bool dropped = wait_until([&audio] { return audio->discards() > 0; });
  const std::size_t before = audio->samples().size();
  worker.play(Cue::limit);
  const bool finished = wait_until([&audio] { return audio->finishes() > 0; });

  // Then
  EXPECT_TRUE(begun);
  EXPECT_TRUE(dropped);
  EXPECT_EQ(before, 480U);
  EXPECT_TRUE(finished);
  EXPECT_EQ(audio->samples().size(), before + limit);
}

TEST(SoundWorkerTest, TheSettingOfTheSystemSilences) {
  // What is tested: A cue while the system's interface sounds are switched
  //   off, and another after the user switched them on.
  // Success criteria: Nothing is opened for the first; the second plays.
  // Why it matters: The user's choice for the desktop counts for NewGUI too,
  //   also when it changes while the program runs (ADR-163).
  //
  // Given
  const auto audio = std::make_shared<FakeAudio>();
  audio->on = false;
  SoundWorker worker(system_with(audio));

  // When
  worker.play(Cue::notice);
  std::this_thread::sleep_for(50ms);
  const int opened = audio->opened;
  audio->on = true;
  worker.play(Cue::limit);
  const bool finished = wait_until([&audio] { return audio->finishes() > 0; });

  // Then
  EXPECT_EQ(opened, 0);
  EXPECT_TRUE(finished);
}

TEST(SoundWorkerTest, ADeviceThatFailsIsTriedAgainLater) {
  // What is tested: Cues without a device, at once and after the pause (200 ms
  //   here), and with a device that is gone when it is written to; then with
  //   one that works.
  // Success criteria: Within the pause the device is not tried again; after
  //   it, it is; the last cue plays.
  // Why it matters: A sound server may start or end while the program runs;
  //   without one, a program must not try to connect for every sound
  //   (ADR-163).
  //
  // Given
  const auto audio = std::make_shared<FakeAudio>();
  audio->refuse = true;
  SoundWorker worker(system_with(audio));

  // When
  worker.play(Cue::limit);
  const bool tried = wait_until([&audio] { return audio->opened == 1; });
  worker.play(Cue::limit);
  std::this_thread::sleep_for(50ms);
  const int within_pause = audio->opened;
  audio->refuse = false;
  audio->gone = true;
  std::this_thread::sleep_for(200ms);
  worker.play(Cue::limit);
  const bool tried_again = wait_until([&audio] { return audio->opened == 2; });
  audio->gone = false;
  std::this_thread::sleep_for(300ms);
  worker.play(Cue::limit);
  const bool finished = wait_until([&audio] { return audio->finishes() > 0; });

  // Then
  EXPECT_TRUE(tried);
  EXPECT_EQ(within_pause, 1);
  EXPECT_TRUE(tried_again);
  EXPECT_TRUE(finished);
}

TEST(SoundWorkerTest, ADeviceThatHangsHoldsNobodyUp) {
  // What is tested: A device whose opening does not return: play(), stop() and
  //   the end of the worker.
  // Success criteria: All of it together takes less than 2 seconds, and
  //   end() says that the thread goes on.
  // Why it matters: A sound server that takes the connection and never answers
  //   keeps a caller for 30 seconds (ADR-163); no window may wait for that,
  //   nor the end of the program.
  //
  // Given
  const auto audio = std::make_shared<FakeAudio>();
  const auto release = std::make_shared<std::atomic<bool>>(false);
  const auto returned = std::make_shared<std::atomic<bool>>(false);
  SoundSystem system = system_with(audio);
  system.open = [audio, release, returned] -> std::unique_ptr<AudioOutput> {
    audio->opened++;
    while (!*release) {
      std::this_thread::sleep_for(1ms);
    }
    *returned = true;
    return nullptr;
  };

  // When
  const auto begin = std::chrono::steady_clock::now();
  bool ended = true;
  bool hangs = false;
  {
    SoundWorker worker(std::move(system));
    worker.play(Cue::notice);
    hangs = wait_until([&audio] { return audio->opened == 1; });
    worker.play(Cue::notice);
    worker.stop();
    ended = worker.end();
  }
  const auto taken = std::chrono::steady_clock::now() - begin;
  *release = true;
  const bool came_back = wait_until([&returned] { return returned->load(); });

  // Then
  EXPECT_TRUE(hangs);
  EXPECT_FALSE(ended);
  EXPECT_LT(taken, 2s);
  EXPECT_TRUE(came_back);
}

TEST(SoundWorkerTest, ThePlayerTakesItselfOut) {
  // What is tested: An SdlSoundPlayer installed as the program's player, on
  //   the system the test runs on, with or without a device; its end.
  // Success criteria: It is the default while it exists; afterwards there is
  //   none, and sound::play() is harmless.
  // Why it matters: main() makes the player and leaves it at its end, while
  //   other threads may still play.
  //
  // When
  bool installed = false;
  {
    platform::SdlSoundPlayer player;
    player.set_volume(0);
    sound::Player::set_default(&player);
    installed = sound::Player::get_default() == &player;
    sound::play(Cue::limit);
  }
  const sound::Player* const afterwards = sound::Player::get_default();
  sound::play(Cue::limit);

  // Then
  EXPECT_TRUE(installed);
  EXPECT_EQ(afterwards, nullptr);
}

}  // namespace
