/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "support/scoped_look.hpp"
#include <libngui/look/palette.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>

#include <array>
#include <string>
#include <string_view>

namespace ngui::test {

// A look and a color scheme that a snapshot of a look is drawn in.
struct LookVariant {
  // the look's id: "be", "haiku", "flat"
  std::string_view look;
  // "light" or "dark"
  std::string_view scheme;

  [[nodiscard]] bool dark() const { return scheme == "dark"; }
};

// Every look in both color schemes: the snapshots of a look are drawn in
// all of them (ADR-089).
inline constexpr std::array<LookVariant, 6> look_variants{{
    {.look = "be", .scheme = "light"},
    {.look = "be", .scheme = "dark"},
    {.look = "haiku", .scheme = "light"},
    {.look = "haiku", .scheme = "dark"},
    {.look = "flat", .scheme = "light"},
    {.look = "flat", .scheme = "dark"},
}};

// The light and the dark scheme of one look, for tests that draw a look of
// their own (its pictures, its display lists).
inline constexpr std::array<std::string_view, 2> color_schemes{"light", "dark"};

// The palette of the scheme that is current: Palette::dark() or
// Palette::light(). A reference that stays valid, unlike the copy
// Palette::current() returns, for DrawContext::palette.
inline const look::Palette& scheme_palette() {
  return look::Palette::current().is_dark() ? look::Palette::dark()
                                            : look::Palette::light();
}

// The colors of \a scheme current (Palette::set_current()) for the duration
// of a test, as Application::set_color_scheme() makes them for a look
// without colors of its own; the previous ones current again afterwards.
// Windows made in the scope take them, and views outside a window too.
class ScopedScheme {
 public:
  explicit ScopedScheme(std::string_view scheme)
      : previous_(look::Palette::current()) {
    look::Palette::set_current(scheme == "dark" ? look::Palette::dark()
                                                : look::Palette::light());
  }

  ~ScopedScheme() { look::Palette::set_current(previous_); }

  ScopedScheme(const ScopedScheme&) = delete;
  ScopedScheme& operator=(const ScopedScheme&) = delete;
  ScopedScheme(ScopedScheme&&) = delete;
  ScopedScheme& operator=(ScopedScheme&&) = delete;

 private:
  look::Palette previous_;
};

// \a variant's look and color scheme current for the duration of a test.
class ScopedLookVariant {
 public:
  explicit ScopedLookVariant(const LookVariant& variant)
      : look_(variant.look), scheme_(variant.scheme) {}

 private:
  ScopedLook look_;
  ScopedScheme scheme_;
};

// The snapshot options of \a variant: its look and scheme, with \a backend,
// \a scale and \a tolerance.
inline SnapshotOptions variant_options(const LookVariant& variant, float scale,
                                       Tolerance tolerance,
                                       std::string_view backend = "skia") {
  return {.look = std::string(variant.look),
          .scheme = std::string(variant.scheme),
          .backend = std::string(backend),
          .scale = scale,
          .tolerance = tolerance};
}

}  // namespace ngui::test
