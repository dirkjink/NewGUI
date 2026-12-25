// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// Memory for the pixels of an image, the one allocation whose failure is an
// Error and not the end of the program: its size comes from outside, up to 2
// GiB, and little else is lost when it fails (ADR-151).

#include <libngui/error.hpp>

#include <expected>
#include <new>
#include <utility>

namespace ngui::gfx::details {

// Calls \a allocate, which only makes room for pixels or copies them;
// out_of_memory if there is none.
template <typename Allocate>
[[nodiscard]] std::expected<void, Error> try_allocate_pixels(
    Allocate&& allocate) {
  try {
    std::forward<Allocate>(allocate)();
  } catch (const std::bad_alloc&) {
    return failure(ErrorCode::out_of_memory, "no memory for the pixels");
  }
  return {};
}

}  // namespace ngui::gfx::details
