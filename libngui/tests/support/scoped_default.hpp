/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

namespace ngui::test {

// \a value as the process's default of T (Clock, text::TextSystem) for the
// duration of a test, none afterwards, also when an ASSERT_* ends the test:
// set_default() keeps the pointer, which would name a destroyed object.
template <typename T>
class ScopedDefault {
 public:
  explicit ScopedDefault(T* value) { T::set_default(value); }

  ~ScopedDefault() { T::set_default(nullptr); }

  ScopedDefault(const ScopedDefault&) = delete;
  ScopedDefault& operator=(const ScopedDefault&) = delete;
  ScopedDefault(ScopedDefault&&) = delete;
  ScopedDefault& operator=(ScopedDefault&&) = delete;
};

}  // namespace ngui::test
