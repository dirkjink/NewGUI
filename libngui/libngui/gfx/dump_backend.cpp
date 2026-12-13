/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/dump_backend.hpp>

#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>

#include <libngui/gfx/private/dump_number.hpp>

namespace ngui::gfx {

DumpSurface::DumpSurface(Size device, float scale)
    : device_(device), scale_(scale) {}

Size DumpSurface::device_size() const { return device_; }

float DumpSurface::scale() const { return scale_; }

extension::SurfaceKind DumpSurface::kind() const {
  return extension::SurfaceKind::cpu_raster;
}

std::optional<extension::CpuPixels> DumpSurface::pixels() const {
  return std::nullopt;
}

const std::string& DumpSurface::text() const { return text_; }

DumpBackend::~DumpBackend() {
  ImageRegistry::get_default().detach_backend(*this);
}

extension::Caps DumpBackend::capabilities() const { return extension::Caps{}; }

ImageHandle DumpBackend::create_image(const extension::PixelData& pixels) {
  if (!pixels.is_valid()) {
    return 0;
  }
  return ++last_image_;
}

void DumpBackend::release_image(ImageHandle /*image*/) {}

extension::SurfaceRef DumpBackend::create_window_surface(
    const extension::NativeWindow& window, extension::SurfaceKind kind) {
  // A CPU surface of the window's size in device pixels; the CPU
  // presenter shows it (specification 12).
  if (kind != extension::SurfaceKind::cpu_raster) {
    return nullptr;
  }
  return create_offscreen_surface({std::round(window.size.w * window.scale),
                                   std::round(window.size.h * window.scale)},
                                  window.scale);
}

extension::SurfaceRef DumpBackend::create_offscreen_surface(Size device,
                                                            float scale) {
  if (device.is_empty() || !device.is_finite() || !(scale > 0) ||
      !std::isfinite(scale)) {
    return nullptr;
  }
  return std::make_shared<DumpSurface>(device, scale);
}

void DumpBackend::resize_surface(extension::Surface& surface, Size device,
                                 float scale) {
  auto* dump = dynamic_cast<DumpSurface*>(&surface);
  if (dump == nullptr || device.is_empty() || !device.is_finite() ||
      !(scale > 0) || !std::isfinite(scale)) {
    return;
  }
  dump->device_ = device;
  dump->scale_ = scale;
}

void DumpBackend::begin_frame(extension::Surface& surface, const Color& clear) {
  current_ = dynamic_cast<DumpSurface*>(&surface);
  if (current_ == nullptr) {
    return;
  }
  current_->frame_ =
      std::format("frame device=[{} {}] scale={} clear=({} {} {} {})\n",
                  details::dump_number(current_->device_.w),
                  details::dump_number(current_->device_.h),
                  details::dump_number(current_->scale_),
                  details::dump_number(clear.r), details::dump_number(clear.g),
                  details::dump_number(clear.b), details::dump_number(clear.a));
}

void DumpBackend::render(const DisplayList& list, Point offset) {
  if (current_ == nullptr) {
    return;
  }
  current_->frame_ +=
      std::format("render offset=({} {})\n", details::dump_number(offset.x),
                  details::dump_number(offset.y));
  current_->frame_ += dump_text(list);
}

void DumpBackend::end_frame(extension::Surface& surface) {
  if (current_ == nullptr || current_ != &surface) {
    return;
  }
  current_->text_ = std::move(current_->frame_);
  current_->frame_.clear();
  current_ = nullptr;
}

}  // namespace ngui::gfx
