// SPDX-FileCopyrightText: 2006-2008 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Icon.cpp (commit b1d497bb69). NewGUI:
// every bitmap is converted to rgba32 first (Haiku also kept RGB32 and the
// big-endian spaces), so the opaque and transparent variants are the rgba32
// ones; an opaque source keeps alpha 255.

#include <libngui/widgets/private/control_icon.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <limits>
#include <memory>
#include <span>
#include <utility>

namespace ngui::widgets::details {

namespace {

// A copy of \a bitmap in rgba32 (Haiku's _ConvertToRGB32()).
std::expected<std::unique_ptr<gfx::Bitmap>, Error> to_rgba32(
    const gfx::Bitmap& bitmap) {
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::invalid_argument, "the bitmap is not valid");
  }
  if (bitmap.color_space() == gfx::ColorSpace::rgba32) {
    auto copy = std::make_unique<gfx::Bitmap>(bitmap);
    if (!copy->is_valid()) {
      return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
    }
    return copy;
  }
  auto converted =
      std::make_unique<gfx::Bitmap>(bitmap.bounds(), gfx::ColorSpace::rgba32);
  if (!converted->is_valid()) {
    return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
  }
  if (auto imported = converted->import_bits(bitmap); !imported.has_value()) {
    return std::unexpected(imported.error());
  }
  converted->set_logical_size(bitmap.logical_size());
  return converted;
}

// The part of an rgba32 \a bitmap that is not fully transparent, with
// \a keep_aspect the same margin cut from every side (Haiku's _TrimBitmap()).
std::expected<std::unique_ptr<gfx::Bitmap>, Error> trimmed_bitmap(
    const gfx::Bitmap& bitmap, bool keep_aspect) {
  const std::span<const std::uint8_t> bits = bitmap.bits();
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
      const std::int32_t alpha_at = (y * bpr) + (x * 4) + 3;
      if (bits[static_cast<std::size_t>(alpha_at)] != 0) {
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
  const std::span<std::uint8_t> dst = trimmed->bits();
  const std::int32_t dst_bpr = trimmed->bytes_per_row();
  const auto row_bytes = static_cast<std::size_t>(right - left + 1) * 4;
  for (std::int32_t y = top; y <= bottom; y++) {
    const std::int32_t from = (y * bpr) + (left * 4);
    const std::int32_t to = (y - top) * dst_bpr;
    std::ranges::copy(bits.subspan(static_cast<std::size_t>(from), row_bytes),
                      dst.subspan(static_cast<std::size_t>(to)).begin());
  }
  const gfx::Size size = bitmap.logical_size();
  trimmed->set_logical_size({static_cast<float>(right - left + 1) * size.w /
                                 static_cast<float>(width),
                             static_cast<float>(bottom - top + 1) * size.h /
                                 static_cast<float>(height)});
  return trimmed;
}

// \a value as a byte, clamped to 0 to 255.
std::uint8_t to_byte(float value) {
  return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 255.0F));
}

// Line \a y of \a bits and the lines after it, \a bpr bytes per row; none
// without bits.
template <typename Byte>
std::span<Byte> row_at(std::span<Byte> bits, std::int32_t y, std::int32_t bpr) {
  return bits.empty() ? bits
                      : bits.subspan(static_cast<std::size_t>(y) *
                                     static_cast<std::size_t>(bpr));
}

// make_bitmaps(): one line of \a pixels pixels from \a f_row into the normal
// line \a n_row and, if not empty, the clicked, disabled and disabled clicked
// lines.
void derive_row(std::span<const std::uint8_t> f_row,
                std::span<std::uint8_t> n_row, std::span<std::uint8_t> c_row,
                std::span<std::uint8_t> d_row, std::span<std::uint8_t> dc_row,
                std::int32_t pixels) {
  for (std::int32_t x = 0; x < pixels; x++) {
    const std::size_t offset = static_cast<std::size_t>(x) * 4;
    const std::span<const std::uint8_t> f = f_row.subspan(offset, 4);
    const std::span<std::uint8_t> n = n_row.subspan(offset, 4);
    n[0] = f[0];
    n[1] = f[1];
    n[2] = f[2];
    n[3] = f[3];

    // clicked bits are darker (lame method...)
    if (!c_row.empty()) {
      const std::span<std::uint8_t> c = c_row.subspan(offset, 4);
      c[0] = to_byte(static_cast<float>(n[0]) * 0.8F);
      c[1] = to_byte(static_cast<float>(n[1]) * 0.8F);
      c[2] = to_byte(static_cast<float>(n[2]) * 0.8F);
      c[3] = f[3];
    }

    // disabled bits have less opacity
    if (!d_row.empty()) {
      const std::span<std::uint8_t> d = d_row.subspan(offset, 4);
      // A whole gray value, as in Haiku.
      // NOLINTBEGIN(bugprone-integer-division)
      const auto gray =
          static_cast<float>(((n[0] * 10) + (n[1] * 60) + (n[2] * 30)) / 100);
      // NOLINTEND(bugprone-integer-division)
      d[0] = to_byte(gray + ((static_cast<float>(n[0]) - gray) * 0.3F));
      d[1] = to_byte(gray + ((static_cast<float>(n[1]) - gray) * 0.3F));
      d[2] = to_byte(gray + ((static_cast<float>(n[2]) - gray) * 0.3F));
      d[3] = to_byte(static_cast<float>(f[3]) * 0.3F);

      // disabled bits have less contrast (lame method...)
      if (!dc_row.empty()) {
        const std::span<std::uint8_t> dc = dc_row.subspan(offset, 4);
        dc[0] = to_byte(static_cast<float>(d[0]) * 0.8F);
        dc[1] = to_byte(static_cast<float>(d[1]) * 0.8F);
        dc[2] = to_byte(static_cast<float>(d[2]) * 0.8F);
        dc[3] = to_byte(static_cast<float>(f[3]) * 0.3F);
      }
    }
  }
}

}  // namespace

bool ControlIcon::has_state(IconState which) {
  switch (which) {
    case IconState::inactive:
    case IconState::active:
    case IconState::partially_active:
      return true;
  }
  // a value outside the enumeration, only possible through a cast
  return false;
}

std::unique_ptr<gfx::Bitmap>& ControlIcon::slot(IconState which,
                                                bool disabled) {
  auto& list = disabled ? disabled_ : enabled_;
  return list.at(static_cast<std::size_t>(which));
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

  icon_.reset();
  for (auto& slot : enabled_) {
    slot.reset();
  }
  for (auto& slot : disabled_) {
    slot.reset();
  }
  return make_bitmaps(**rgba, flags);
}

std::expected<void, Error> ControlIcon::set_to(const gfx::Icon& icon,
                                               IconFlags flags) {
  // the size of an icon says where it is on the screen: nothing to trim
  flags.clear(IconFlag::trim);
  flags.clear(IconFlag::trim_keep_aspect);
  const auto bitmap = icon.bitmap(1);
  if (!bitmap.has_value()) {
    return std::unexpected(bitmap.error());
  }
  if (auto made = set_to(**bitmap, flags); !made.has_value()) {
    return made;
  }
  icon_ = icon;
  flags_ = flags;
  scale_ = 1;
  return {};
}

void ControlIcon::prepare(float scale) {
  if (!icon_.has_value() || scale == scale_) {
    return;
  }
  // without one for this scale, those of the last one are drawn
  const auto bitmap = icon_->bitmap(scale);
  if (bitmap.has_value() && make_bitmaps(**bitmap, flags_).has_value()) {
    scale_ = scale;
  }
}

std::expected<void, Error> ControlIcon::set_bitmap(const gfx::Bitmap* bitmap,
                                                   IconState which,
                                                   bool disabled) {
  // a programming error: asserted and refused (ADR-138), instead of the
  // exception of the array
  const bool known = has_state(which);
  assert(known && "an icon state outside the enumeration");
  if (!known) {
    return failure(ErrorCode::invalid_argument, "no such icon state");
  }
  // from now on single bitmaps, which prepare() must not replace
  icon_.reset();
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
  // a programming error: asserted, and there is no such bitmap (ADR-138)
  const bool known = has_state(which);
  assert(known && "an icon state outside the enumeration");
  if (!known) {
    return nullptr;
  }
  const auto& list = disabled ? disabled_ : enabled_;
  return list.at(static_cast<std::size_t>(which)).get();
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
  const gfx::Size size = bitmap.logical_size();
  const auto make = [&bounds, size]() {
    auto made = std::make_unique<gfx::Bitmap>(bounds, gfx::ColorSpace::rgba32);
    made->set_logical_size(size);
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

  // Empty for the bitmaps not made.
  const auto bits_of = [](const std::unique_ptr<gfx::Bitmap>& made) {
    return made != nullptr ? made->bits() : std::span<std::uint8_t>();
  };
  const std::span<const std::uint8_t> bits = bitmap.bits();
  const std::span<std::uint8_t> n_bits = normal->bits();
  const std::span<std::uint8_t> d_bits = bits_of(disabled);
  const std::span<std::uint8_t> c_bits = bits_of(clicked);
  const std::span<std::uint8_t> dc_bits = bits_of(disabled_clicked);
  const std::int32_t nbpr = normal->bytes_per_row();
  const std::int32_t fbpr = bitmap.bytes_per_row();
  // NewGUI: the pixel counts instead of bounds().width(), which can lose a
  // pixel away from 0, 0; no more than the bitmaps made from the bounds hold
  const std::int32_t pixels =
      std::min(bitmap.pixel_width(), normal->pixel_width());
  const std::int32_t lines =
      std::min(bitmap.pixel_height(), normal->pixel_height());
  // transparent version (B_RGBA32: blue, green, red, alpha)
  for (std::int32_t y = 0; y < lines; y++) {
    derive_row(row_at(bits, y, fbpr), row_at(n_bits, y, nbpr),
               row_at(c_bits, y, nbpr), row_at(d_bits, y, nbpr),
               row_at(dc_bits, y, nbpr), pixels);
  }

  // make the partially-on bitmaps a copy of the on bitmaps
  if (flags.has(IconFlag::create_partially_active)) {
    auto partial = std::make_unique<gfx::Bitmap>(*clicked);
    auto disabled_partial =
        disabled_clicked != nullptr
            ? std::make_unique<gfx::Bitmap>(*disabled_clicked)
            : nullptr;
    if (!partial->is_valid() ||
        (disabled_partial != nullptr && !disabled_partial->is_valid())) {
      return failure(ErrorCode::out_of_memory, "no bitmap for the icon");
    }
    slot(IconState::partially_active, false) = std::move(partial);
    if (disabled_partial != nullptr) {
      slot(IconState::partially_active, true) = std::move(disabled_partial);
    }
  }
  slot(IconState::inactive, false) = std::move(normal);
  slot(IconState::inactive, true) = std::move(disabled);
  slot(IconState::active, false) = std::move(clicked);
  slot(IconState::active, true) = std::move(disabled_clicked);
  return {};
}

}  // namespace ngui::widgets::details
