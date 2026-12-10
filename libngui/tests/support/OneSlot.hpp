/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstddef>
#include <new>

namespace ngui::test {

// An allocation of one slot for the class-specific operator new and delete
// of a test's class: an object gets the slot whenever it is free, others the
// heap. So a new object takes the address of the one destroyed last, as an
// allocator may do (MSVC's did), and code that finds an object again by its
// address after a hook mistakes the new one for it. \a Tag separates the
// slots of different classes.
template <typename Tag>
class OneSlot {
 public:
  static constexpr std::size_t kSize = 1024;

  static void* Allocate(std::size_t size) {
    if (!sUsed && size <= kSize) {
      sUsed = true;
      return sSlot;
    }
    return ::operator new(size);
  }

  static void Free(void* object) {
    if (object == static_cast<void*>(sSlot)) {
      sUsed = false;
    } else {
      ::operator delete(object);
    }
  }

  static bool Used() { return sUsed; }

 private:
  alignas(std::max_align_t) static inline std::byte sSlot[kSize];
  static inline bool sUsed = false;
};

}  // namespace ngui::test
