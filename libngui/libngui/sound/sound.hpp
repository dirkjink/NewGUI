// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Interface sounds: which sound a message makes, the cues, and the
/// Player that a program installs to hear them.

#include <libngui/export.hpp>

#include <cstdint>
#include <optional>

namespace ngui::sound {

/// A sound by what it says, not by how it sounds.
enum class Cue : std::uint8_t {
  notice,   ///< Something to read.
  warning,  ///< Look here before going on.
  error,    ///< It did not work.
  done,     ///< It worked.
  removed,  ///< Something is gone.
  limit     ///< No further here.
};

/// Whether the library was built with sound (the CMake option
/// `LIBNGUI_WITH_SOUND`). Without, the functions of this namespace do nothing
/// and nothing is ever assigned, enabled or installed; a program needs no
/// \c \#if for that. It does not say whether a player is installed or a device
/// is there.
/// \return true if the library was built with sound.
[[nodiscard]] LIBNGUI_EXPORT bool is_available();

/// Assigns \a cue to the messages whose what is \a command, in place of an
/// earlier one. It is heard as an Invoker sends one of them
///
/// - because of the user: while a looper dispatches a mouse or key event, an
///   item chosen in the system's menu bar or an action of assistive
///   technology. A call of the program, scripting and the repeats of a held
///   key are silent;
/// - and as the first one of that event: the others it causes are silent.
///
/// The code is the program's own: two parts of it that use the same one share
/// the cue. Thread-safe (\ref threads).
/// \param command The what of the messages.
/// \param cue What to play.
LIBNGUI_EXPORT void assign(std::uint32_t command, Cue cue);

/// Takes back assign(); nothing if no cue is assigned. Thread-safe.
/// \param command The what of the messages, silent from now on.
LIBNGUI_EXPORT void unassign(std::uint32_t command);

/// The cue of the messages whose what is \a command. Thread-safe.
/// \param command The what of the messages.
/// \return The cue assign() gave them; std::nullopt if none.
[[nodiscard]] LIBNGUI_EXPORT std::optional<Cue> assigned(std::uint32_t command);

/// Plays \a cue, whoever asks: for what only the program knows, for example
/// that saving worked. Returns at once. Silent without a player, while sound
/// is not enabled, and if the same cue began less than 50 ms ago. Thread-safe.
///
/// A sound must not say anything alone: show it on the screen too.
/// \param cue What to play.
LIBNGUI_EXPORT void play(Cue cue);

/// Switches all sounds of the program off or on, for a setting of the program.
/// Off also ends what is being played. The cues assigned and the player stay.
/// Thread-safe, at any time.
/// \param enabled false for silence; true has no effect with the environment
/// variable `NGUI_SOUND=0`, which is read once, at the first use.
LIBNGUI_EXPORT void set_enabled(bool enabled);

/// Whether sounds are switched on; true from the start. Thread-safe.
/// \return What set_enabled() set; always false with `NGUI_SOUND=0` and in a
/// library without sound.
[[nodiscard]] LIBNGUI_EXPORT bool is_enabled();

/// What makes the cues audible. A program installs one with set_default().
/// The functions of this namespace call it from any thread, but one at a time
/// and with a lock held: its members return at once and call none of these
/// functions.
class LIBNGUI_EXPORT Player {
 public:
  Player() = default;
  virtual ~Player() = default;
  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;
  Player(Player&&) = delete;
  Player& operator=(Player&&) = delete;

  /// Begins to play \a cue and returns without waiting for its end. What it
  /// cannot play, for example without an audio device, it leaves out.
  /// \param cue What to play.
  virtual void play(Cue cue) = 0;
  /// Ends what is being played.
  virtual void stop() = 0;

  /// The player of the program. Thread-safe.
  /// \return The installed player, not owned by the caller; nullptr if none.
  [[nodiscard]] static Player* get_default();
  /// Installs \a player; nullptr for silence. Thread-safe. Once it returns, no
  /// call to the previous player runs or follows, so that one may be
  /// destroyed.
  /// \param player The player, not owned; it must stay until another one or
  /// nullptr takes its place.
  static void set_default(Player* player);
};

}  // namespace ngui::sound
