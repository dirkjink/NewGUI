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

namespace ngui::detail {

namespace {

// A copy of \a bitmap in rgba32 (Haiku's _ConvertToRGB32()).
std::expected<std::unique_ptr<gfx::Bitmap>, Error> ToRgba32(
    const gfx::Bitmap& bitmap) {
  if (!bitmap.is_valid()) {
    return Failure(ErrorCode::InvalidArgument, "the bitmap is not valid");
  }
  if (bitmap.color_space() == gfx::ColorSpace::rgba32) {
    return std::make_unique<gfx::Bitmap>(bitmap);
  }
  auto converted =
      std::make_unique<gfx::Bitmap>(bitmap.bounds(), gfx::ColorSpace::rgba32);
  if (!converted->is_valid()) {
    return Failure(ErrorCode::OutOfMemory, "no bitmap for the icon");
  }
  if (auto imported = converted->import_bits(bitmap); !imported.has_value()) {
    return std::unexpected(imported.error());
  }
  return converted;
}

// The part of an rgba32 \a bitmap that is not fully transparent, with
// \a keepAspect the same margin cut from every side (Haiku's _TrimBitmap()).
std::expected<std::unique_ptr<gfx::Bitmap>, Error> Trimmed(
    const gfx::Bitmap& bitmap, bool keepAspect) {
  const std::uint8_t* bits = bitmap.bits().data();
  const int32 bpr = bitmap.bytes_per_row();
  // NewGUI: the pixel counts instead of Bounds().Width(), which can lose a
  // pixel away from 0, 0
  const int32 width = bitmap.pixel_width();
  const int32 height = bitmap.pixel_height();
  int32 left = std::numeric_limits<int32>::max();
  int32 top = std::numeric_limits<int32>::max();
  int32 right = -1;
  int32 bottom = -1;
  for (int32 y = 0; y < height; y++) {
    for (int32 x = 0; x < width; x++) {
      if (bits[y * bpr + x * 4 + 3] != 0) {
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
      }
    }
  }
  if (right < 0) {
    return Failure(ErrorCode::InvalidArgument,
                   "the bitmap is fully transparent");
  }

  if (keepAspect) {
    const int32 inset =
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
    return Failure(ErrorCode::OutOfMemory, "no bitmap for the icon");
  }
  std::uint8_t* dst = trimmed->bits().data();
  const int32 dstBpr = trimmed->bytes_per_row();
  for (int32 y = top; y <= bottom; y++) {
    std::memcpy(dst + static_cast<std::ptrdiff_t>((y - top) * dstBpr),
                bits + static_cast<std::ptrdiff_t>(y * bpr) +
                    static_cast<std::ptrdiff_t>(left * 4),
                static_cast<std::size_t>(right - left + 1) * 4);
  }
  return trimmed;
}

}  // namespace

std::unique_ptr<gfx::Bitmap>& ControlIcon::_Slot(BIconState which,
                                                 bool disabled) {
  auto& list = disabled ? fDisabled : fEnabled;
  return list[static_cast<std::size_t>(which)];
}

std::expected<void, Error> ControlIcon::SetTo(const gfx::Bitmap& bitmap,
                                              BIconFlags flags) {
  auto rgba = ToRgba32(bitmap);
  if (!rgba.has_value()) {
    return std::unexpected(rgba.error());
  }

  // trim the bitmap, if requested
  if (flags.HasAny(BIconFlag::Trim | BIconFlag::TrimKeepAspect)) {
    auto trimmed = Trimmed(**rgba, flags.Has(BIconFlag::TrimKeepAspect));
    if (!trimmed.has_value()) {
      return std::unexpected(trimmed.error());
    }
    *rgba = std::move(*trimmed);
  }

  for (auto& slot : fEnabled) {
    slot.reset();
  }
  for (auto& slot : fDisabled) {
    slot.reset();
  }
  return _MakeBitmaps(**rgba, flags);
}

std::expected<void, Error> ControlIcon::SetBitmap(const gfx::Bitmap* bitmap,
                                                  BIconState which,
                                                  bool disabled) {
  if (bitmap == nullptr) {
    _Slot(which, disabled).reset();
    return {};
  }
  auto rgba = ToRgba32(*bitmap);
  if (!rgba.has_value()) {
    return std::unexpected(rgba.error());
  }
  _Slot(which, disabled) = std::move(*rgba);
  return {};
}

const gfx::Bitmap* ControlIcon::Bitmap(BIconState which, bool disabled) const {
  const auto& list = disabled ? fDisabled : fEnabled;
  return list[static_cast<std::size_t>(which)].get();
}

bool ControlIcon::IsEmpty() const {
  const auto none = [](const std::unique_ptr<gfx::Bitmap>& slot) {
    return slot == nullptr;
  };
  return std::ranges::all_of(fEnabled, none) &&
         std::ranges::all_of(fDisabled, none);
}

// The normal bitmap and, as \a flags ask, the darker active one, the paler
// disabled ones and copies for partially active (Haiku's _MakeBitmaps(),
// its B_RGBA32 branch).
std::expected<void, Error> ControlIcon::_MakeBitmaps(const gfx::Bitmap& bitmap,
                                                     BIconFlags flags) {
  const gfx::Rect bounds = bitmap.bounds();
  const auto make = [&bounds]() {
    auto made = std::make_unique<gfx::Bitmap>(bounds, gfx::ColorSpace::rgba32);
    return made->is_valid() ? std::move(made) : nullptr;
  };
  auto normal = make();
  if (normal == nullptr) {
    return Failure(ErrorCode::OutOfMemory, "no bitmap for the icon");
  }
  std::unique_ptr<gfx::Bitmap> disabled;
  // Make only the bitmaps asked for.
  // NOLINTNEXTLINE(bugprone-assignment-in-if-condition)
  if (flags.Has(BIconFlag::CreateDisabled) && (disabled = make()) == nullptr) {
    return Failure(ErrorCode::OutOfMemory, "no bitmap for the icon");
  }
  std::unique_ptr<gfx::Bitmap> clicked;
  // NOLINTBEGIN(bugprone-assignment-in-if-condition): as above
  if (flags.HasAny(BIconFlag::CreateActive |
                   BIconFlag::CreatePartiallyActive) &&
      (clicked = make()) == nullptr) {
    // NOLINTEND(bugprone-assignment-in-if-condition)
    return Failure(ErrorCode::OutOfMemory, "no bitmap for the icon");
  }
  std::unique_ptr<gfx::Bitmap> disabledClicked;
  // Make only the bitmaps asked for.
  // NOLINTBEGIN(bugprone-assignment-in-if-condition)
  if (disabled != nullptr && clicked != nullptr &&
      (disabledClicked = make()) == nullptr) {
    // NOLINTEND(bugprone-assignment-in-if-condition)
    return Failure(ErrorCode::OutOfMemory, "no bitmap for the icon");
  }

  const std::uint8_t* fBits = bitmap.bits().data();
  std::uint8_t* nBits = normal->bits().data();
  std::uint8_t* dBits = disabled != nullptr ? disabled->bits().data() : nullptr;
  std::uint8_t* cBits = clicked != nullptr ? clicked->bits().data() : nullptr;
  std::uint8_t* dcBits =
      disabledClicked != nullptr ? disabledClicked->bits().data() : nullptr;
  const int32 nbpr = normal->bytes_per_row();
  const int32 fbpr = bitmap.bytes_per_row();
  // NewGUI: the pixel counts instead of Bounds().Width(), which can lose a
  // pixel away from 0, 0; no more than the bitmaps made from the bounds hold
  const int32 pixels = std::min(bitmap.pixel_width(), normal->pixel_width());
  const int32 lines = std::min(bitmap.pixel_height(), normal->pixel_height());
  const auto byte = [](float value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f));
  };
  // transparent version (B_RGBA32: blue, green, red, alpha)
  for (int32 y = 0; y < lines; y++) {
    for (int32 x = 0; x < pixels; x++) {
      const int32 offset = 4 * x;
      const std::uint8_t* f =
          fBits + static_cast<std::ptrdiff_t>(y * fbpr) + offset;
      std::uint8_t* n = nBits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
      n[0] = f[0];
      n[1] = f[1];
      n[2] = f[2];
      n[3] = f[3];

      // clicked bits are darker (lame method...)
      if (cBits != nullptr) {
        std::uint8_t* c =
            cBits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
        c[0] = byte(static_cast<float>(n[0]) * 0.8f);
        c[1] = byte(static_cast<float>(n[1]) * 0.8f);
        c[2] = byte(static_cast<float>(n[2]) * 0.8f);
        c[3] = f[3];
      }

      // disabled bits have less opacity
      if (dBits != nullptr) {
        std::uint8_t* d =
            dBits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
        // A whole gray value, as in Haiku.
        // NOLINTBEGIN(bugprone-integer-division)
        const float gray =
            static_cast<float>((n[0] * 10 + n[1] * 60 + n[2] * 30) / 100);
        // NOLINTEND(bugprone-integer-division)
        d[0] = byte(gray + (static_cast<float>(n[0]) - gray) * 0.3f);
        d[1] = byte(gray + (static_cast<float>(n[1]) - gray) * 0.3f);
        d[2] = byte(gray + (static_cast<float>(n[2]) - gray) * 0.3f);
        d[3] = byte(static_cast<float>(f[3]) * 0.3f);

        // disabled bits have less contrast (lame method...)
        if (dcBits != nullptr) {
          std::uint8_t* dc =
              dcBits + static_cast<std::ptrdiff_t>(y * nbpr) + offset;
          dc[0] = byte(static_cast<float>(d[0]) * 0.8f);
          dc[1] = byte(static_cast<float>(d[1]) * 0.8f);
          dc[2] = byte(static_cast<float>(d[2]) * 0.8f);
          dc[3] = byte(static_cast<float>(f[3]) * 0.3f);
        }
      }
    }
  }

  // make the partially-on bitmaps a copy of the on bitmaps
  if (flags.Has(BIconFlag::CreatePartiallyActive)) {
    _Slot(BIconState::PartiallyActive, false) =
        std::make_unique<gfx::Bitmap>(*clicked);
    if (disabledClicked != nullptr) {
      _Slot(BIconState::PartiallyActive, true) =
          std::make_unique<gfx::Bitmap>(*disabledClicked);
    }
  }
  _Slot(BIconState::Inactive, false) = std::move(normal);
  _Slot(BIconState::Inactive, true) = std::move(disabled);
  _Slot(BIconState::Active, false) = std::move(clicked);
  _Slot(BIconState::Active, true) = std::move(disabledClicked);
  return {};
}

}  // namespace ngui::detail
