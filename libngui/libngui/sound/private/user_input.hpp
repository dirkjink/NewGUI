// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// How the messaging tells the sounds that the user is behind what happens
// (ADR-163).

#include <libngui/sound/sound.hpp>

#include <cstdint>

namespace ngui::sound::details {

// Who is behind what a thread does.
enum class Origin : std::uint8_t {
  program,          // the program, or a cue was played for the event already
  message_of_user,  // a message that was sent because of the user's input
  user              // the user's input itself
};

// While it exists, what happens on this thread has the origin given. Scopes
// nest; the outer one goes on afterwards.
class UserInput {
 public:
  explicit UserInput(Origin origin);
  // trivial only in a library without sound
  // NOLINTNEXTLINE(performance-trivially-destructible)
  ~UserInput();
  UserInput(const UserInput&) = delete;
  UserInput& operator=(const UserInput&) = delete;
  UserInput(UserInput&&) = delete;
  UserInput& operator=(UserInput&&) = delete;

 private:
  Origin outer_;
};

// Who is behind what this thread does now.
[[nodiscard]] Origin origin();

// Whether a message with the what \a command, sent now, is
// Origin::message_of_user where it arrives: the user is behind it, and it has
// no cue of its own, which would be the one sound of the event.
[[nodiscard]] bool is_message_of_user(std::uint32_t command);

// A message with the what \a command was sent: plays its cue, if it has one,
// this is the user's doing and nothing was played for the event yet.
void message_sent(std::uint32_t command);

// Plays \a cue, what a widget has to say about the user's input, unless
// something was played for the event already or the program is behind it.
void answer_user(Cue cue);

}  // namespace ngui::sound::details
