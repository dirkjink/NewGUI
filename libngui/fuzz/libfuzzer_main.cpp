/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// libFuzzer's entry point LLVMFuzzerTestOneInput for one fuzz target, built
// from the target file and this file (../cmake/libngui-fuzz-targets.cmake,
// libngui_add_fuzz_target): with libFuzzer in the fuzz build
// (LIBNGUI_FUZZING, Clang only), with regression_main.cpp in every test run.
// A broken invariant aborts, which is a finding there and a failed test here.

#include "fuzz_target.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <span>

namespace {

ngui::test::FuzzFunction& target() {
  static ngui::test::FuzzFunction value = nullptr;
  return value;
}

}  // namespace

namespace ngui::test {

FuzzTargetRegistration::FuzzTargetRegistration(const char* name,
                                               FuzzFunction function) {
  if (target() != nullptr) {
    std::fputs(
        std::format("fuzz target {}: only one target per executable\n", name)
            .c_str(),
        stderr);
    std::abort();
  }
  target() = function;
}

void fuzz_check_failed(const char* expression, const char* file, int line) {
  std::fputs(
      std::format("{}:{}: fuzz invariant failed: {}\n", file, line, expression)
          .c_str(),
      stderr);
  std::abort();
}

}  // namespace ngui::test

// NOLINTNEXTLINE(readability-identifier-naming): libFuzzer's name
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
  target()(std::span<const std::uint8_t>(data, size));
  return 0;
}
