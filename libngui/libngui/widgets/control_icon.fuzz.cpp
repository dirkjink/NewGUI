/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>

namespace {

// A control that draws nothing, to set icons on.
class FuzzControl : public ngui::widgets::Control {
 public:
  FuzzControl()
      : ngui::widgets::Control(ngui::gfx::Rect{0, 0, 10, 10}, "fuzz", "",
                               nullptr, ngui::follow_left_top,
                               ngui::ViewFlag::will_draw) {}
};

}  // namespace

LIBNGUI_FUZZ_TARGET(ControlIcon) {
  // What is tested: set_icon() of a control with a bitmap of 0 to 40 ×
  // 0 to 40 pixels in any color space (no space and invalid sizes
  // included), its pixels from the input, and arbitrary flags (trimmed,
  // with active, partially active and disabled bitmaps).
  // Success criteria: No crash or sanitizer report; on success every
  // bitmap made is rgba32 and as large as the inactive one, which is no
  // larger than the input; on failure the icon is as it was.
  // Why it matters: Icons come from files and other programs; Haiku's
  // pixel loops (BIcon) must stay inside the bitmaps for any input.
  //
  // Given
  if (data.size() < 4) {
    return;
  }
  const auto width = static_cast<float>(data[0] % 41);
  const auto height = static_cast<float>(data[1] % 41);
  const auto space = static_cast<ngui::gfx::ColorSpace>(data[2] % 15);
  const auto flags = ngui::IconFlags::from_raw(
      static_cast<std::uint32_t>(data[3] & 0x1f) << 8);
  ngui::gfx::Bitmap bitmap({0, 0, width, height}, space);
  if (bitmap.is_valid() && !bitmap.bits().empty()) {
    const std::size_t size = std::min(bitmap.bits().size(), data.size() - 4);
    std::memcpy(bitmap.bits().data(), data.data() + 4, size);
  }
  FuzzControl control;

  // When
  const auto set = control.set_icon(&bitmap, flags);

  // Then
  const ngui::gfx::Bitmap* inactive =
      control.icon_bitmap(ngui::IconState::inactive);
  if (!set.has_value()) {
    if (inactive != nullptr) {
      std::abort();
    }
    return;
  }
  if (inactive == nullptr || inactive->bounds().width() > width ||
      inactive->bounds().height() > height) {
    std::abort();
  }
  for (const auto state : {ngui::IconState::inactive, ngui::IconState::active,
                           ngui::IconState::partially_active}) {
    for (const bool disabled : {false, true}) {
      const ngui::gfx::Bitmap* made = control.icon_bitmap(state, disabled);
      if (made != nullptr &&
          (made->color_space() != ngui::gfx::ColorSpace::rgba32 ||
           !(made->bounds() == inactive->bounds()))) {
        std::abort();
      }
    }
  }
}
