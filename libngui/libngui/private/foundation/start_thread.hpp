// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// Starts a thread of the library.

#include <libngui/details/platform_config.hpp>

#include <exception>
#include <thread>
#include <utility>

namespace ngui::details {

// A thread that runs \a work; throws std::system_error as std::thread's
// constructor does, which the caller handles.
//
// With Microsoft's C++ library a std::terminate_handler holds only for the
// thread that set it, and a new thread starts without one. The thread takes
// over the handler of the one that starts it, so that a program that set its
// own in main() hears of an exception on every thread of the library
// (ADR-161). Elsewhere the handler is the process's, and nothing is to do.
template <typename Work>
[[nodiscard]] std::thread start_thread(Work work) {
#if LIBNGUI_IS(OS_WINDOWS)
  return std::thread(
      [handler = std::get_terminate(), work = std::move(work)]() mutable {
        std::set_terminate(handler);
        work();
      });
#else
  return std::thread(std::move(work));
#endif
}

}  // namespace ngui::details
