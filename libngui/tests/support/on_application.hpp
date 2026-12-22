/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/looper_port.hpp>

#include <chrono>
#include <expected>
#include <type_traits>

namespace ngui::test {

// Runs \a work on the thread of \a app, which a test::Driver runs on a thread
// of its own, and waits for it: the members that change an application check
// the thread. Returns what \a work returned, a std::expected (void counts as
// one of void), or why it did not run.
template <typename Work>
auto on_application(Application& app, Work work) {
  using Returned = std::invoke_result_t<Work>;
  using Result = std::conditional_t<std::is_void_v<Returned>,
                                    std::expected<void, Error>, Returned>;
  Result result;
  const auto ran = ngui::details::run_on_looper(
      Messenger(&app),
      [&work, &result](Looper& /*app*/) {
        if constexpr (std::is_void_v<Returned>) {
          work();
        } else {
          result = work();
        }
      },
      std::chrono::seconds(10));
  return ran.has_value() ? result : Result(std::unexpected(ran.error()));
}

}  // namespace ngui::test
