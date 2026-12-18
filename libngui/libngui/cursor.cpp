/*
 * Copyright 2006-2009, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/kits/app/Cursor.cpp (commit b1d497bb69), without
// the app_server: a cursor is a platform::extension::CursorSpec. The R5 cursor
// data are turned into an image as Haiku's ServerCursor did (a set color bit is
// black, a clear one white, the mask decides what is shown). CursorState
// takes the part of Haiku's ServerApp that decides which cursor shows.

#include <libngui/cursor.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <utility>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <libngui/private/application_private.hpp>
#include <libngui/private/cursor_state.hpp>

namespace ngui {

namespace {

constexpr std::size_t r5_cursor_size = 68;

}  // namespace

Cursor::Cursor(StandardCursor id) {
  shape_.system = static_cast<std::uint8_t>(id);
}

Cursor::Cursor(const gfx::Bitmap& bitmap, gfx::Point hotspot) {
  if (!bitmap.is_valid()) {
    valid_ = false;
    return;
  }
  // the pixel counts: bounds().width() can lose a pixel away from 0, 0
  const std::int32_t width = bitmap.pixel_width();
  const std::int32_t height = bitmap.pixel_height();
  // the pixels as B_RGBA32 (B, G, R, A), then as R, G, B, A
  gfx::Bitmap rgba(
      {0, 0, static_cast<float>(width), static_cast<float>(height)},
      gfx::ColorSpace::rgba32);
  if (!rgba.is_valid() ||
      !rgba.import_bits(bitmap.bits(), bitmap.bytes_per_row(), 0,
                        bitmap.color_space())
           .has_value()) {
    valid_ = false;
    return;
  }
  auto image = std::make_shared<platform::extension::CursorImage>();
  image->width = width;
  image->height = height;
  const auto clamp = [](float value, std::int32_t size) {
    if (!std::isfinite(value)) {
      return 0.0F;
    }
    return std::clamp(std::floor(value), 0.0F, static_cast<float>(size - 1));
  };
  image->hotspot = {clamp(hotspot.x, width), clamp(hotspot.y, height)};
  image->rgba.resize(static_cast<std::size_t>(width) *
                     static_cast<std::size_t>(height) * 4);
  const std::span<const std::uint8_t> bits = rgba.bits();
  for (std::int32_t y = 0; y < height; y++) {
    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4;
    const std::span<const std::uint8_t> from =
        bits.subspan(static_cast<std::size_t>(y) *
                         static_cast<std::size_t>(rgba.bytes_per_row()),
                     row_bytes);
    const std::span<std::uint8_t> to =
        std::span(image->rgba)
            .subspan(static_cast<std::size_t>(y) * row_bytes, row_bytes);
    for (std::size_t x = 0; x < row_bytes; x += 4) {
      to[x] = from[x + 2];
      to[x + 1] = from[x + 1];
      to[x + 2] = from[x];
      to[x + 3] = from[x + 3];
    }
  }
  shape_.image = std::move(image);
}

std::expected<Cursor, Error> Cursor::from_svg(std::span<const std::byte> svg,
                                              float scale) {
  if (!(scale > 0) || !std::isfinite(scale)) {
    return failure(ErrorCode::invalid_argument, "the scale is not positive");
  }
  const gfx::VectorIconRenderer* renderer =
      gfx::VectorIconRenderer::get_default();
  if (renderer == nullptr) {
    return failure(ErrorCode::not_supported, "no vector icon renderer");
  }
  const std::expected<gfx::Size, Error> intrinsic =
      renderer->intrinsic_size(svg);
  if (!intrinsic.has_value()) {
    return std::unexpected(intrinsic.error());
  }
  const float width = std::ceil(intrinsic->w * scale);
  const float height = std::ceil(intrinsic->h * scale);
  if (!(width >= 1) || !(height >= 1) || !(width <= svg_max_size) ||
      !(height <= svg_max_size)) {
    return failure(ErrorCode::invalid_argument,
                   "the cursor is too large or empty");
  }

  gfx::Bitmap bitmap({0, 0, width, height}, gfx::ColorSpace::rgba32);
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::out_of_memory, "no bitmap for the cursor");
  }
  if (const auto drawn = renderer->render(svg, bitmap); !drawn.has_value()) {
    return std::unexpected(drawn.error());
  }
  const std::expected<std::optional<gfx::Point>, Error> center =
      renderer->circle_center(svg, svg_hotspot_id, {width, height});
  if (!center.has_value()) {
    return std::unexpected(center.error());
  }

  Cursor cursor(bitmap, center->value_or(gfx::Point{0, 0}));
  if (!cursor.init_check().has_value()) {
    return std::unexpected(cursor.init_check().error());
  }
  return cursor;
}

Cursor::Cursor(std::span<const std::byte> cursor_data) {
  // R5's format: size (16), depth (1), hot spot y and x, 32 bytes of
  // colors, 32 bytes of mask, rows of two bytes, the leftmost pixel in the
  // top bit
  const auto at = [cursor_data](std::size_t index) {
    return std::to_integer<std::uint8_t>(cursor_data[index]);
  };
  if (cursor_data.size() != r5_cursor_size || at(0) != 16 || at(1) != 1 ||
      at(2) > 15 || at(3) > 15) {
    valid_ = false;
    return;
  }
  auto image = std::make_shared<platform::extension::CursorImage>();
  image->width = 16;
  image->height = 16;
  image->hotspot = {static_cast<float>(at(3)), static_cast<float>(at(2))};
  image->rgba.resize(static_cast<std::size_t>(16 * 16 * 4));
  for (std::size_t y = 0; y < 16; y++) {
    for (std::size_t x = 0; x < 16; x++) {
      const std::size_t byte = (y * 2) + (x / 8);
      const auto bit = static_cast<std::uint8_t>(0x80 >> (x % 8));
      const bool black = (at(4 + byte) & bit) != 0;
      const bool shown = (at(36 + byte) & bit) != 0;
      const std::span<std::uint8_t> pixel =
          std::span(image->rgba).subspan((y * 16 + x) * 4, 4);
      const auto level = static_cast<std::uint8_t>(shown && !black ? 255 : 0);
      pixel[0] = level;
      pixel[1] = level;
      pixel[2] = level;
      pixel[3] = static_cast<std::uint8_t>(shown ? 255 : 0);
    }
  }
  shape_.image = std::move(image);
}

std::expected<void, Error> Cursor::init_check() const {
  if (!valid_) {
    return failure(ErrorCode::invalid_argument, "no valid cursor data");
  }
  return {};
}

bool Cursor::operator==(const Cursor& other) const {
  return valid_ == other.valid_ && shape_ == other.shape_;
}

const platform::extension::CursorSpec& Cursor::shape() const { return shape_; }

// #pragma mark - CursorState

namespace details {

CursorState& CursorState::get_default() {
  static CursorState state;
  return state;
}

void CursorState::set_app_cursor(
    const platform::extension::CursorSpec& cursor) {
  const std::scoped_lock lock(lock_);
  app_ = cursor;
  apply();
}

void CursorState::set_view_cursor(
    const std::optional<platform::extension::CursorSpec>& cursor) {
  const std::scoped_lock lock(lock_);
  view_ = cursor;
  apply();
}

void CursorState::hide() {
  const std::scoped_lock lock(lock_);
  hide_level_++;
  apply();
}

void CursorState::show() {
  const std::scoped_lock lock(lock_);
  if (hide_level_ > 0) {
    hide_level_--;
  }
  apply();
}

void CursorState::obscure() {
  const std::scoped_lock lock(lock_);
  obscured_ = true;
  apply();
}

void CursorState::mouse_moved() {
  const std::scoped_lock lock(lock_);
  if (!obscured_) {
    return;
  }
  obscured_ = false;
  apply();
}

bool CursorState::is_hidden() const {
  const std::scoped_lock lock(lock_);
  return hide_level_ > 0;
}

void CursorState::platform_changed() {
  const std::scoped_lock lock(lock_);
  shown_on_ = nullptr;
  shown_.reset();
  visible_.reset();
  apply();
}

platform::extension::CursorSpec CursorState::shown() const {
  const std::scoped_lock lock(lock_);
  return view_.value_or(app_);
}

bool CursorState::is_visible() const {
  const std::scoped_lock lock(lock_);
  return hide_level_ == 0 && !obscured_;
}

void CursorState::apply() {
  const details::PlatformUse use;
  platform::extension::Platform* platform = use.get();
  if (platform == nullptr) {
    return;
  }
  if (platform != shown_on_) {
    // a new platform shows nothing of ours yet
    shown_on_ = platform;
    shown_.reset();
    visible_.reset();
  }
  const platform::extension::CursorSpec shape = view_.value_or(app_);
  if (!shown_.has_value() || !(*shown_ == shape)) {
    shown_ = shape;
    platform->set_cursor(shape);
  }
  const bool visible = hide_level_ == 0 && !obscured_;
  if (visible_ != visible) {
    visible_ = visible;
    platform->set_cursor_visible(visible);
  }
}

}  // namespace details

}  // namespace ngui
