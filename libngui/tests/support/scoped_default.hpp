/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

namespace ngui::test {

// \a value as the process's default of T (Clock, text::TextSystem) for the
// duration of a test, none afterwards, also when an ASSERT_* ends the test:
// set_default() keeps the pointer, which would name a destroyed object. A test
// that changes the default meanwhile calls set_default() itself.
template <typename T>
class ScopedDefault {
 public:
  // \a value is an object of a class derived from T, const if
  // T::set_default() takes a const one.
  template <typename Value>
  explicit ScopedDefault(Value* value) {
    T::set_default(value);
  }

  ~ScopedDefault() { T::set_default(nullptr); }

  ScopedDefault(const ScopedDefault&) = delete;
  ScopedDefault& operator=(const ScopedDefault&) = delete;
  ScopedDefault(ScopedDefault&&) = delete;
  ScopedDefault& operator=(ScopedDefault&&) = delete;
};

}  // namespace ngui::test
