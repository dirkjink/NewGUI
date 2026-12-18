/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#include <libngui/gfx/picture.hpp>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <utility>

namespace ngui::gfx {

Picture::Picture() = default;

Picture::Picture(gfx::DisplayListRef recording)
    : recording_(std::move(recording)) {}

Picture::Picture(const Bitmap& bitmap) {
  // the list takes a reference to the image of its own
  const gfx::ImageHandle image = bitmap.image();
  if (image == 0) {
    return;
  }
  const gfx::Rect pixels = bitmap.bounds();
  const gfx::Rect area = {0, 0, pixels.width(), pixels.height()};
  gfx::Canvas canvas(area);
  canvas.draw_image(image, area, area);
  recording_ = canvas.finish();
}

bool Picture::is_valid() const { return recording_ != nullptr; }

const gfx::DisplayListRef& Picture::display_list() const { return recording_; }

gfx::Rect Picture::bounds() const {
  return recording_ != nullptr ? recording_->bounds() : gfx::Rect{};
}

void Picture::draw(gfx::Canvas& canvas, gfx::Point where) const {
  if (recording_ != nullptr) {
    canvas.draw_list(recording_, where);
  }
}

}  // namespace ngui::gfx
