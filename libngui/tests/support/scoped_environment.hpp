/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/details/platform_config.hpp>

#include <cstdlib>
#include <string>

namespace ngui::test {

// Sets an environment variable for the life of the object.
class ScopedEnvironment {
 public:
  ScopedEnvironment(const char* name, const char* value) : name_(name) {
#if LIBNGUI_IS(OS_WINDOWS)
    (void)_putenv_s(name, value);
#else
    (void)setenv(name, value, 1);
#endif
  }

  ~ScopedEnvironment() {
#if LIBNGUI_IS(OS_WINDOWS)
    (void)_putenv_s(name_.c_str(), "");
#else
    (void)unsetenv(name_.c_str());
#endif
  }

  ScopedEnvironment(const ScopedEnvironment&) = delete;
  ScopedEnvironment& operator=(const ScopedEnvironment&) = delete;
  ScopedEnvironment(ScopedEnvironment&&) = delete;
  ScopedEnvironment& operator=(ScopedEnvironment&&) = delete;

 private:
  std::string name_;
};

}  // namespace ngui::test
