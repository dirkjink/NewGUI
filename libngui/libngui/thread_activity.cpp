// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/thread_activity.hpp>

#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/private/looper_port.hpp>

#include <optional>

namespace ngui {

std::optional<ThreadActivity> current_activity() noexcept {
  const Looper* looper = details::looper_of_this_thread();
  if (looper == nullptr) {
    return std::nullopt;
  }
  ThreadActivity activity{.looper = looper->name()};
  if (const Message* message = looper->current_message(); message != nullptr) {
    activity.message = message->what;
  }
  return activity;
}

}  // namespace ngui
