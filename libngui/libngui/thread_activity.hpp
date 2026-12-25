// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief current_activity(): what the calling thread is doing, for a report
/// of an error that ends the program.

#include <libngui/export.hpp>

#include <cstdint>
#include <optional>
#include <string_view>

namespace ngui {

/// What a looper's thread is doing.
struct ThreadActivity {
  /// The name of the looper (Handler::name()), for a window its title when it
  /// was made; empty if it has none. Valid while the looper keeps the name.
  std::string_view looper;
  /// The `what` of the message it is handling; std::nullopt between messages,
  /// while the application handles an event of the platform, and after a
  /// handler took the message (Looper::detach_current_message()).
  std::optional<std::uint32_t> message = std::nullopt;
};

/// The looper that runs on the calling thread and the message it is handling.
///
/// For a program's own std::terminate_handler: an exception that leaves a
/// hook ends the program (ADR-151), and this tells which window it was and
/// what it was doing. It allocates nothing, takes no lock and does not throw,
/// so it also works when memory has run out. See the guide "When an error
/// ends the program" (docs/fatal-errors.md).
/// \return The activity; std::nullopt on a thread without a running looper,
/// such as the clock's or one of the program's own.
[[nodiscard]] LIBNGUI_EXPORT std::optional<ThreadActivity>
current_activity() noexcept;

}  // namespace ngui
