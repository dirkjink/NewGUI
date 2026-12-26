// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/sound/sound.hpp>

#include <libngui/clock.hpp>
#include <libngui/private/foundation/environment.hpp>
#include <libngui/sound/private/user_input.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::sound {

namespace {

// The same cue does not begin again sooner.
constexpr Clock::Time shortest_interval = std::chrono::milliseconds(50);

// Whether NGUI_SOUND switches the sounds off, whatever the program calls.
bool silenced_by_environment() {
  static constexpr std::array<std::string_view, 8> names = {
      "0", "false", "no", "off", "1", "true", "yes", "on"};
  const std::optional<std::size_t> choice =
      ngui::details::environment_choice("NGUI_SOUND", names);
  return choice.has_value() && *choice < 4;
}

// The settings of the process. Invariant: the player is called with the lock
// held, so that Player::set_default() returns only after such a call ended.
struct Settings {
  std::mutex lock;
  std::map<std::uint32_t, Cue> cues;
  std::map<Cue, Clock::Time> begun;  // when each cue began last
  Player* player = nullptr;
  bool enabled = true;
  const bool silenced = silenced_by_environment();
};

Settings& settings() {
  static Settings value;
  return value;
}

// Who is behind what happens on this thread.
details::Origin& current_origin() {
  thread_local details::Origin value = details::Origin::program;
  return value;
}

// Plays \a cue; the caller holds the lock of \a now.
void play_locked(Settings& now, Cue cue) {
  if (now.player == nullptr || !now.enabled || now.silenced) {
    return;
  }
  const Clock::Time time = Clock::get_default().now();
  if (const auto last = now.begun.find(cue); last != now.begun.end()) {
    // a clock set back, or another one, does not silence the cue
    const Clock::Time passed = time - last->second;
    if (passed >= Clock::Time::zero() && passed < shortest_interval) {
      return;
    }
  }
  now.begun[cue] = time;
  now.player->play(cue);
}

}  // namespace

bool is_available() { return true; }

void assign(std::uint32_t command, Cue cue) {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  now.cues[command] = cue;
}

void unassign(std::uint32_t command) {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  now.cues.erase(command);
}

std::optional<Cue> assigned(std::uint32_t command) {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  const auto found = now.cues.find(command);
  return found != now.cues.end() ? std::optional(found->second) : std::nullopt;
}

void play(Cue cue) {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  play_locked(now, cue);
}

void set_enabled(bool enabled) {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  now.enabled = enabled;
  if (!enabled && now.player != nullptr) {
    now.player->stop();
  }
}

bool is_enabled() {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  return now.enabled && !now.silenced;
}

Player* Player::get_default() {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  return now.player;
}

void Player::set_default(Player* player) {
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  now.player = player;
  now.begun.clear();
}

namespace details {

UserInput::UserInput(Origin origin)
    : outer_(std::exchange(current_origin(), origin)) {}

UserInput::~UserInput() { current_origin() = outer_; }

Origin origin() { return current_origin(); }

bool is_message_of_user(std::uint32_t command) {
  return current_origin() == Origin::user && !assigned(command).has_value();
}

void answer_user(Cue cue) {
  if (current_origin() == Origin::user) {
    current_origin() = Origin::program;
    sound::play(cue);
  }
}

void message_sent(std::uint32_t command) {
  if (current_origin() != Origin::user) {
    return;
  }
  Settings& now = settings();
  const std::scoped_lock lock(now.lock);
  if (const auto found = now.cues.find(command); found != now.cues.end()) {
    current_origin() = Origin::program;
    play_locked(now, found->second);
  }
}

}  // namespace details

}  // namespace ngui::sound
