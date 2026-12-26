// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The sounds of a library built without them (LIBNGUI_WITH_SOUND=OFF,
// ADR-163), in place of sound.cpp: every function does nothing.

#include <libngui/sound/private/user_input.hpp>
#include <libngui/sound/sound.hpp>

#include <cstdint>
#include <optional>

namespace ngui::sound {

bool is_available() { return false; }

void assign(std::uint32_t /*command*/, Cue /*cue*/) {}

void unassign(std::uint32_t /*command*/) {}

std::optional<Cue> assigned(std::uint32_t /*command*/) { return std::nullopt; }

void play(Cue /*cue*/) {}

void set_enabled(bool /*enabled*/) {}

bool is_enabled() { return false; }

Player* Player::get_default() { return nullptr; }

void Player::set_default(Player* /*player*/) {}

namespace details {

UserInput::UserInput(Origin origin) : outer_(origin) {}

UserInput::~UserInput() = default;

Origin origin() { return Origin::program; }

bool is_message_of_user(std::uint32_t /*command*/) { return false; }

void answer_user(Cue /*cue*/) {}

void message_sent(std::uint32_t /*command*/) {}

}  // namespace details

}  // namespace ngui::sound
