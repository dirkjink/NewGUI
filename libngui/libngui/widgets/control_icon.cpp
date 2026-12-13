/*
 * Copyright 2006-2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Icon.cpp (commit b1d497bb69). NewGUI:
 * every bitmap is converted to rgba32 first (Haiku also kept RGB32 and the
 * big-endian spaces), so the opaque and transparent variants are the rgba32
 * ones; an opaque source keeps alpha 255.
 *
 * Authors (Haiku):
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Ingo Weinhold <ingo_weinhold@gmx.de>
 */
#include <libngui/widgets/private/control_icon.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>

namespace ngui::widgets::details {

namespace {

// A copy of \a bitmap in rgba32 (Haiku's _ConvertToRGB32()).
std::expected<std::unique_ptr<gfx::Bitmap>, Error> to_rgba32(
    const gfx::Bitmap& bitmap) {
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::invalid_argument, "the bitmap is not valid");
  }
  if (bitmap.color_space() == gfx::ColorSpace::rgba32) {
    return std::make_unique<gfx::Bitmap>(bitmap);
  }
  auto converted =
      std::make_unique<gfx::Bitmap>(bitmap.bounds(), gfx::ColorSpace::rgba32);
  if (!converted->is_valid()) {
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }
  if (auto imported = converted->import_bits(bitmap); !imported.has_value()) {
    return std::unexpected(imported.error());
  }
  return converted;
}

// The part of an rgba32 \a bitmap that is not fully transparent, with
// \a keep_aspect the same margin cut from every side (Haiku's _TrimBitmap()).
std::expected<std::unique_ptr<gfx::Bitmap>, Error> trimmed_bitmap(
    const gfx::Bitmap& bitmap, bool keep_aspect) {
  const std::uint8_t* bits = bitmap.bits().data();
  const std::int32_t bpr = bitmap.bytes_per_row();
  // NewGUI: the pixel counts instead of bounds().width(), which can lose a
  // pixel away from 0, 0
  const std::int32_t width = bitmap.pixel_width();
  const std::int32_t height = bitmap.pixel_height();
  std::int32_t left = std::numeric_limits<std::int32_t>::max();
  std::int32_t top = std::numeric_limits<std::int32_t>::max();
  std::int32_t right = -1;
  std::int32_t bottom = -1;
  for (std::int32_t y = 0; y < height; y++) {
    for (std::int32_t x = 0; x < width; x++) {
      if (bits[(y * bpr) + (x * 4) + 3] != 0) {
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
      }
    }
  }
  if (right < 0) {
    return failure(ErrorCode::invalid_argument,
                   "the bitmap is fully transparent");
  }

  if (keep_aspect) {
    const std::int32_t inset =
        std::min({left, top, width - 1 - right, height - 1 - bottom});
    left = top = inset;
    right = width - 1 - inset;
    bottom = height - 1 - inset;
  }

  // NewGUI: pixel counts
  auto trimmed = std::make_unique<gfx::Bitmap>(
      gfx::Rect{0, 0, static_cast<float>(right - left + 1),
                static_cast<float>(bottom - top + 1)},
      gfx::ColorSpace::rgba32);
  if (!trimmed->is_valid()) {
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }
  std::uint8_t* dst = trimmed->bits().data();
  const std::int32_t dst_bpr = trimmed->bytes_per_row();
  for (std::int32_t y = top; y <= bottom; y++) {
    std::memcpy(dst + static_cast<std::ptrdiff_t>((y - top) * dst_bpr),
                bits + static_cast<std::ptrdiff_t>(y * bpr) +
                    static_cast<std::ptrdiff_t>(left * 4),
                static_cast<std::size_t>(right - left + 1) * 4);
  }
  return trimmed;
}

}  // namespace

std::unique_ptr<gfx::Bitmap>& ControlIcon::slot(IconState which,
                                                bool disabled) {
  auto& list = disabled ? disabled_ : enabled_;
  return list[static_cast<std::size_t>(which)];
}

std::expected<void, Error> ControlIcon::set_to(const gfx::Bitmap& bitmap,
                                               IconFlags flags) {
  auto rgba = to_rgba32(bitmap);
  if (!rgba.has_value()) {
    return std::unexpected(rgba.error());
  }

  // trim the bitmap, if requested
  if (flags.has_any(IconFlag::trim | IconFlag::trim_keep_aspect)) {
    auto trimmed =
        trimmed_bitmap(**rgba, flags.has(IconFlag::trim_keep_aspect));
    if (!trimmed.has_value()) {
      return std::unexpected(trimmed.error());
    }
    *rgba = std::move(*trimmed);
  }

  for (auto& slot : enabled_) {
    slot.reset();
  }
  for (auto& slot : disabled_) {
    slot.reset();
  }
  return make_bitmaps(**rgba, flags);
}

std::expected<void, Error> ControlIcon::set_bitmap(const gfx::Bitmap* bitmap,
                                                   IconState which,
                                                   bool disabled) {
  if (bitmap == nullptr) {
    slot(which, disabled).reset();
    return {};
  }
  auto rgba = to_rgba32(*bitmap);
  if (!rgba.has_value()) {
    return std::unexpected(rgba.error());
  }
  slot(which, disabled) = std::move(*rgba);
  return {};
}

const gfx::Bitmap* ControlIcon::bitmap(IconState which, bool disabled) const {
  const auto& list = disabled ? disabled_ : enabled_;
  return list[static_cast<std::size_t>(which)].get();
}

bool ControlIcon::is_empty() const {
  const auto none = [](const std::unique_ptr<gfx::Bitmap>& slot) {
    return slot == nullptr;
  };
  return std::ranges::all_of(enabled_, none) &&
         std::ranges::all_of(disabled_, none);
}

// The normal bitmap and, as \a flags ask, the darker active one, the paler
// disabled ones and copies for partially active (Haiku's _MakeBitmaps(),
// its B_RGBA32 branch).
std::expected<void, Error> ControlIcon::make_bitmaps(const gfx::Bitmap& bitmap,
                                                     IconFlags flags) {
  const gfx::Rect bounds = bitmap.bounds();
  const auto make = [&bounds]() {
    auto made = std::make_unique<gfx::Bitmap>(bounds, gfx::ColorSpace::rgba32);
    return made->is_valid() ? std::move(made) : nullptr;
  };
  auto normal = make();
  if (normal == nullptr) {
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }
  std::unique_ptr<gfx::Bitmap> disabled;
  // Make only the bitmaps asked for.
  // NOLINTNEXTLINE(bugprone-assignment-in-if-condition)
  if (flags.has(IconFlag::create_disabled) && (disabled = make()) == nullptr) {
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }
  std::unique_ptr<gfx::Bitmap> clicked;
  // NOLINTBEGIN(bugprone-assignment-in-if-condition): as above
  if (flags.has_any(IconFlag::create_active |
                    IconFlag::create_partially_active) &&
      (clicked = make()) == nullptr) {
    // NOLINTEND(bugprone-assignment-in-if-condition)
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }
  std::unique_ptr<gfx::Bitmap> disabled_clicked;
  // Make only the bitmaps asked for.
  // NOLINTBEGIN(bugprone-assignment-in-if-condition)
  if (disabled != nullptr && clicked != nullptr &&
      (disabled_clicked = make()) == nullptr) {
    // NOLINTEND(bugprone-assignment-in-if-condition)
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }

  const std::uint8_t* bits = bitmap.bits().data();
  std::uint8_t* n_bits = normal->bits().data();
  std::uint8_t* d_bits =
      disabled != nullptr ? disabled->bits().data() : nullptr;
  std::uint8_t* c_bits = clicked != nullptr ? clicked->bits().data() : nullptr;
  std::uint8_t* dc_bits =
      disabled_clicked != nullptr ? disabled_clicked->bits().data() : nullptr;
  const std::int32_t nbpr = normal->bytes_per_row();
  const std::int32_t fbpr = bitmap.bytes_per_row();
  // NewGUI: the pixel counts instead of bounds().width(), which can lose a
  // pixel away from 0, 0; no more than the bitmaps made from the bounds hold
  const std::int32_t pixels =
      std::min(bitmap.pixel_width(), normal->pixel_width());
  const std::int32_t lines =
      std::min(bitmap.pixel_height(), normal->pixel_height());
  const auto byte = [](float value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 255.0F));
  };
  // transparent version (B_RGBA32: blue, green, red, alpha)
  for (std::int32_t y = 0; y < lines; y++) {
    for (std::int32_t x = 0; x < pixels; x++) {
      const std::int32_t offset = 4 * x;
      const std::uint8_t* f =
          bits + static_cast<std::ptrdiff_t>(y * fbpr) + offset;
      std::uint8_t* n = n_bits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
      n[0] = f[0];
      n[1] = f[1];
      n[2] = f[2];
      n[3] = f[3];

      // clicked bits are darker (lame method...)
      if (c_bits != nullptr) {
        std::uint8_t* c =
            c_bits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
        c[0] = byte(static_cast<float>(n[0]) * 0.8F);
        c[1] = byte(static_cast<float>(n[1]) * 0.8F);
        c[2] = byte(static_cast<float>(n[2]) * 0.8F);
        c[3] = f[3];
      }

      // disabled bits have less opacity
      if (d_bits != nullptr) {
        std::uint8_t* d =
            d_bits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
        // A whole gray value, as in Haiku.
        // NOLINTBEGIN(bugprone-integer-division)
        const auto gray =
            static_cast<float>((n[0] * 10 + n[1] * 60 + n[2] * 30) / 100);
        // NOLINTEND(bugprone-integer-division)
        d[0] = byte(gray + ((static_cast<float>(n[0]) - gray) * 0.3F));
        d[1] = byte(gray + ((static_cast<float>(n[1]) - gray) * 0.3F));
        d[2] = byte(gray + ((static_cast<float>(n[2]) - gray) * 0.3F));
        d[3] = byte(static_cast<float>(f[3]) * 0.3F);

        // disabled bits have less contrast (lame method...)
        if (dc_bits != nullptr) {
          std::uint8_t* dc =
              dc_bits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
          dc[0] = byte(static_cast<float>(d[0]) * 0.8F);
          dc[1] = byte(static_cast<float>(d[1]) * 0.8F);
          dc[2] = byte(static_cast<float>(d[2]) * 0.8F);
          dc[3] = byte(static_cast<float>(f[3]) * 0.3F);
        }
      }
    }
  }

  // make the partially-on bitmaps a copy of the on bitmaps
  if (flags.has(IconFlag::create_partially_active)) {
    slot(IconState::partially_active, false) =
        std::make_unique<gfx::Bitmap>(*clicked);
    if (disabled_clicked != nullptr) {
      slot(IconState::partially_active, true) =
          std::make_unique<gfx::Bitmap>(*disabled_clicked);
    }
  }
  slot(IconState::inactive, false) = std::move(normal);
  slot(IconState::inactive, true) = std::move(disabled);
  slot(IconState::active, false) = std::move(clicked);
  slot(IconState::active, true) = std::move(disabled_clicked);
  return {};
}

}  // namespace ngui::widgets::details
