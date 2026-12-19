/*
 * Copyright 2006-2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The icon of a control (Haiku's private BIcon): its bitmaps for the
// states, enabled and disabled. Internal.

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/interface_defs.hpp>

#include <array>
#include <expected>
#include <memory>

namespace ngui::widgets::details {

class ControlIcon {
 public:
  // The bitmaps made from \a bitmap as \a flags say (Haiku's SetTo()).
  [[nodiscard]] std::expected<void, Error> set_to(const gfx::Bitmap& bitmap,
                                                  IconFlags flags);
  // Whether \a which is an enumerator; a cast can make one that is not.
  [[nodiscard]] static bool has_state(IconState which);
  // One bitmap, a copy of \a bitmap in rgba32 (nullptr: none). A state that
  // is no enumerator is asserted and refused with invalid_argument.
  [[nodiscard]] std::expected<void, Error> set_bitmap(const gfx::Bitmap* bitmap,
                                                      IconState which,
                                                      bool disabled);
  // The bitmap of the state; nullptr if there is none, and, asserted, for a
  // state that is no enumerator.
  [[nodiscard]] const gfx::Bitmap* bitmap(IconState which, bool disabled) const;
  // Whether it has no bitmap at all.
  [[nodiscard]] bool is_empty() const;

 private:
  [[nodiscard]] std::unique_ptr<gfx::Bitmap>& slot(IconState which,
                                                   bool disabled);
  [[nodiscard]] std::expected<void, Error> make_bitmaps(
      const gfx::Bitmap& bitmap, IconFlags flags);

  std::array<std::unique_ptr<gfx::Bitmap>, 3> enabled_;
  std::array<std::unique_ptr<gfx::Bitmap>, 3> disabled_;
};

}  // namespace ngui::widgets::details
