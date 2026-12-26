// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// How the messaging tells the sounds that the user is behind what happens
// (ADR-163).

#include <cstdint>

namespace ngui::sound::details {

// While it exists, what happens on this thread is the user's doing, or, with
// false, is not. Scopes nest; the outer one goes on afterwards.
class UserInput {
 public:
  explicit UserInput(bool from_user);
  ~UserInput();
  UserInput(const UserInput&) = delete;
  UserInput& operator=(const UserInput&) = delete;
  UserInput(UserInput&&) = delete;
  UserInput& operator=(UserInput&&) = delete;

 private:
  bool outer_;
};

// A message with the what \a command was sent: plays its cue, if it has one,
// this is the user's doing and nothing was played for the event yet.
void message_sent(std::uint32_t command);

}  // namespace ngui::sound::details
