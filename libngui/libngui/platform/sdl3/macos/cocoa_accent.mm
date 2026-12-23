/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The accent color on macOS: NSColor's controlAccentColor in sRGB, heard
// anew on NSSystemColorsDidChangeNotification, which AppKit posts when the
// user picks another one. Made and told on the main thread.

#include <libngui/platform/sdl3/private/system_accent.hpp>

#include <cmath>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>

#import <AppKit/AppKit.h>

namespace ngui::platform::details {

namespace {

std::optional<gfx::Color> read_accent() {
  NSColor* accent =
      [[NSColor controlAccentColor] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
  if (accent == nil) {
    return std::nullopt;
  }
  const auto byte = [](CGFloat component) {
    const double clamped = std::fmin(std::fmax(static_cast<double>(component), 0.0), 1.0);
    return static_cast<std::uint8_t>(std::lround(clamped * 255.0));
  };
  return gfx::Color::from_rgba8(byte(accent.redComponent), byte(accent.greenComponent),
                                byte(accent.blueComponent), 255);
}

class CocoaAccent final : public SystemAccent {
 public:
  explicit CocoaAccent(Changed changed) : changed_(std::move(changed)), color_(read_accent()) {
    observer_ =
        [[NSNotificationCenter defaultCenter] addObserverForName:NSSystemColorsDidChangeNotification
                                                          object:nil
                                                           queue:[NSOperationQueue mainQueue]
                                                      usingBlock:^(NSNotification*) {
                                                        color_changed();
                                                      }];
  }

  ~CocoaAccent() override { [[NSNotificationCenter defaultCenter] removeObserver:observer_]; }

  [[nodiscard]] std::optional<gfx::Color> color() const override {
    const std::scoped_lock lock(lock_);
    return color_;
  }

 private:
  void color_changed() {
    const std::optional<gfx::Color> color = read_accent();
    {
      const std::scoped_lock lock(lock_);
      if (color_ == color) {
        return;
      }
      color_ = color;
    }
    changed_();
  }

  Changed changed_;
  mutable std::mutex lock_;
  std::optional<gfx::Color> color_;
  id observer_ = nil;
};

}  // namespace

std::unique_ptr<SystemAccent> create_system_accent(SystemAccent::Changed changed) {
  return std::make_unique<CocoaAccent>(std::move(changed));
}

}  // namespace ngui::platform::details
