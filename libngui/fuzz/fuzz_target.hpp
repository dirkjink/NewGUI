/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <span>

namespace ngui::test {

/// The body of a fuzz target: receives one input and checks the invariants of
/// the code under test with LIBNGUI_FUZZ_CHECK.
using FuzzFunction = void (*)(std::span<const std::uint8_t> data);

/// Registers a fuzz target: libfuzzer_main.cpp makes it the function behind
/// LLVMFuzzerTestOneInput, which libFuzzer calls in the fuzz build and
/// regression_main.cpp calls with the corpus in every test run.
class FuzzTargetRegistration {
 public:
  FuzzTargetRegistration(const char* name, FuzzFunction function);
};

/// Reports a broken invariant: a test failure in the regression build, an abort
/// (and thus a finding) in the libFuzzer build.
void fuzz_check_failed(const char* expression, const char* file, int line);

/// Calls fuzz_check_failed() unless \a passed: the function behind
/// LIBNGUI_FUZZ_CHECK.
inline void fuzz_check(bool passed, const char* expression, const char* file,
                       int line) {
  if (!passed) {
    fuzz_check_failed(expression, file, line);
  }
}

}  // namespace ngui::test

/// Defines the fuzz target \a Name; the function body follows the macro. The
/// target file is <Name>.fuzz.cpp next to the code it tests (CONVENTION.md,
/// section N6).
/// The body is a static member function of a class in an anonymous namespace,
/// which the definition after the namespace may name: the target keeps
/// internal linkage without a `static` function (misc-use-anonymous-namespace).
#define LIBNGUI_FUZZ_TARGET(Name)                                           \
  namespace {                                                               \
  struct NguiFuzz##Name {                                                   \
    static void run(std::span<const std::uint8_t> data);                    \
  };                                                                        \
  const ::ngui::test::FuzzTargetRegistration ngui_fuzz_registration_##Name( \
      #Name, &NguiFuzz##Name::run);                                         \
  }                                                                         \
  void NguiFuzz##Name::run(std::span<const std::uint8_t> data)

/// Checks an invariant inside a fuzz target.
#define LIBNGUI_FUZZ_CHECK(condition)                                          \
  ::ngui::test::fuzz_check(static_cast<bool>(condition), #condition, __FILE__, \
                           __LINE__)
