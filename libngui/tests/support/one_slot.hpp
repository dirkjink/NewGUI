/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <array>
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
  static constexpr std::size_t slot_size = 1024;

  static void* allocate(std::size_t size) {
    if (!slot_used && size <= slot_size) {
      slot_used = true;
      return slot.data();
    }
    return ::operator new(size);
  }

  static void free(void* object) {
    if (object == static_cast<void*>(slot.data())) {
      slot_used = false;
    } else {
      ::operator delete(object);
    }
  }

  static bool used() { return slot_used; }

 private:
  alignas(
      std::max_align_t) static inline std::array<std::byte, slot_size> slot{};
  static inline bool slot_used = false;
};

}  // namespace ngui::test
