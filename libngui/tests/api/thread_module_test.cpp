/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The thread_local objects of a module loaded at run time against the end of
// Application::run() (ADR-004).

#include "support/recording_looper.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/function_symbol.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_marker = four_char_code("MARK");

using SayLateFarewell = void (*)(std::atomic<int>*);

// ngui_test_say_late_farewell() of tests/plugin/test_thread_module.cpp; the
// module stays loaded until the process ends. nullptr if it cannot be loaded.
SayLateFarewell load_say_late_farewell() {
  constexpr const char* name = "ngui_test_say_late_farewell";
#if defined(_WIN32)
  const HMODULE module = ::LoadLibraryA(LIBNGUI_TEST_THREAD_MODULE);
  if (module == nullptr) {
    return nullptr;
  }
  return ngui::details::function_from_symbol<SayLateFarewell>(
      ngui::details::function_from_symbol<void (*)()>(
          ::GetProcAddress(module, name)));
#else
  void* const module =
      ::dlopen(LIBNGUI_TEST_THREAD_MODULE, RTLD_NOW | RTLD_LOCAL);
  if (module == nullptr) {
    return nullptr;
  }
  return ngui::details::function_from_symbol<SayLateFarewell>(
      ::dlsym(module, name));
#endif
}

TEST(ThreadModuleTest, TheObjectsOfAModuleAreGoneWhenTheApplicationEnds) {
  // What is tested: A looper whose thread has a thread_local object of a
  // module loaded at run time, with a slow destructor (300 ms); the
  // application then quits the looper and ends.
  // Success criteria: When run() returns, the destructor has run.
  // Why it matters: After run() a program may end and unload its look
  // plugins; a destructor of a plugin that is still running then runs code
  // that is gone. run() waits for the thread through a thread_local object
  // of libngui, and with MSVC every module destroys its own objects: whether
  // a plugin's come first there, with libngui as a DLL, was open (ADR-004).
  //
  // Given
  const SayLateFarewell say_late_farewell = load_say_late_farewell();
  ASSERT_NE(say_late_farewell, nullptr) << LIBNGUI_TEST_THREAD_MODULE;
  // outlives a thread that is late
  static std::atomic<int> farewells = 0;
  farewells = 0;
  auto record = std::make_shared<LooperRecord>();
  Application app("application/x-vnd.ngui-thread-module");
  auto owned = std::make_unique<RecordingLooper>(record);
  owned->action = [say_late_farewell](Message&) {
    say_late_farewell(&farewells);
  };
  const Messenger looper = *Looper::run(std::move(owned));
  ASSERT_TRUE(looper.send_message(msg_marker).has_value());
  ASSERT_TRUE(
      record->wait_for_entry("looper:" + std::to_string(msg_marker), 1));
  ASSERT_TRUE(app_messenger().send_message(msg_quit_requested).has_value());

  // When
  (void)app.run();
  const int at_the_end = farewells;

  // Then
  EXPECT_EQ(at_the_end, 1);
}

}  // namespace
