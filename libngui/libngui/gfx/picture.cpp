/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#include <libngui/gfx/picture.hpp>

#include <utility>

#include <libngui/gfx/bitmap.hpp>

namespace ngui {

BPicture::BPicture() = default;

BPicture::BPicture(gfx::DisplayListRef recording)
    : fRecording(std::move(recording)) {}

BPicture::BPicture(const BBitmap& bitmap) {
  // the list takes a reference to the image of its own
  const gfx::ImageHandle image = bitmap.Image();
  if (image == 0) {
    return;
  }
  const gfx::Rect pixels = bitmap.Bounds();
  const gfx::Rect area = {0, 0, pixels.Width(), pixels.Height()};
  gfx::Canvas canvas(area);
  canvas.DrawImage(image, area, area);
  fRecording = canvas.Finish();
}

bool BPicture::IsValid() const { return fRecording != nullptr; }

const gfx::DisplayListRef& BPicture::DisplayList() const { return fRecording; }

gfx::Rect BPicture::Bounds() const {
  return fRecording != nullptr ? fRecording->Bounds() : gfx::Rect{};
}

void BPicture::Draw(gfx::Canvas& canvas, gfx::Point where) const {
  if (fRecording != nullptr) {
    canvas.DrawList(fRecording, where);
  }
}

}  // namespace ngui
