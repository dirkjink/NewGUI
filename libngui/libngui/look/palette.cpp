// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/look/palette.hpp>

#include <libngui/gfx/color.hpp>
#include <libngui/look/private/appearance_listener.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/hsl.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

namespace ngui::look {

namespace {

// Haiku's _kDefaultColors (src/kits/interface/InterfaceDefs.cpp, commit
// b1d497bb69), in the order of ColorRole.
constexpr std::array<std::array<std::uint8_t, 4>, color_role_count>
    default_colors = {{
        {216, 216, 216, 255},  // panel_background
        {216, 216, 216, 255},  // menu_background
        {255, 203, 0, 255},    // window_tab
        {0, 0, 229, 255},      // keyboard_navigation
        {51, 102, 152, 255},   // Desktop
        {153, 153, 153, 255},  // menu_selected_background
        {0, 0, 0, 255},        // menu_item_text
        {0, 0, 0, 255},        // menu_selected_item_text
        {0, 0, 0, 255},        // menu_selected_border
        {0, 0, 0, 255},        // panel_text
        {255, 255, 255, 255},  // document_background
        {0, 0, 0, 255},        // document_text
        {222, 222, 222, 255},  // control_background
        {0, 0, 0, 255},        // control_text
        {172, 172, 172, 255},  // control_border
        {102, 152, 203, 255},  // control_highlight
        {0, 0, 0, 255},        // navigation_pulse
        {255, 255, 255, 255},  // Shine
        {0, 0, 0, 255},        // Shadow
        {255, 255, 216, 255},  // tool_tip_background
        {0, 0, 0, 255},        // tool_tip_text
        {0, 0, 0, 255},        // window_text
        {232, 232, 232, 255},  // window_inactive_tab
        {80, 80, 80, 255},     // window_inactive_text
        {224, 224, 224, 255},  // window_border
        {232, 232, 232, 255},  // window_inactive_border
        {27, 82, 140, 255},    // control_mark
        {255, 255, 255, 255},  // ListBackground
        {190, 190, 190, 255},  // list_selected_background
        {0, 0, 0, 255},        // list_item_text
        {0, 0, 0, 255},        // list_selected_item_text
        {216, 216, 216, 255},  // scroll_bar_thumb
        {51, 102, 187, 255},   // link_text
        {102, 152, 203, 255},  // link_hover
        {145, 112, 155, 255},  // link_visited
        {121, 142, 203, 255},  // link_active
        {50, 150, 255, 255},   // status_bar
        {46, 204, 64, 255},    // Success
        {255, 65, 54, 255},    // Failure
    }};

// Haiku's _kDefaultColorsDark, src/kits/interface/InterfaceDefs.cpp (commit
// b1d497bb69), in the order of ColorRole.
constexpr std::array<std::array<std::uint8_t, 4>, color_role_count>
    dark_colors = {{
        {43, 43, 43, 255},     // panel_background
        {28, 28, 28, 255},     // menu_background
        {227, 73, 17, 255},    // window_tab
        {0, 0, 229, 255},      // keyboard_navigation
        {51, 102, 152, 255},   // Desktop
        {90, 90, 90, 255},     // menu_selected_background
        {255, 255, 255, 255},  // menu_item_text
        {255, 255, 255, 255},  // menu_selected_item_text
        {0, 0, 0, 255},        // menu_selected_border
        {253, 253, 253, 255},  // panel_text
        {0, 0, 0, 255},        // document_background
        {234, 234, 234, 255},  // document_text
        {29, 29, 29, 255},     // control_background
        {230, 230, 230, 255},  // control_text
        {195, 195, 195, 255},  // control_border
        {75, 124, 168, 255},   // control_highlight
        {0, 0, 0, 255},        // navigation_pulse
        {255, 255, 255, 255},  // Shine
        {0, 0, 0, 255},        // Shadow
        {76, 68, 79, 255},     // tool_tip_background
        {255, 255, 255, 255},  // tool_tip_text
        {255, 255, 255, 255},  // window_text
        {203, 32, 9, 255},     // window_inactive_tab
        {255, 255, 255, 255},  // window_inactive_text
        {227, 73, 17, 255},    // window_border
        {203, 32, 9, 255},     // window_inactive_border
        {27, 82, 140, 255},    // control_mark
        {0, 0, 0, 255},        // ListBackground
        {90, 90, 90, 255},     // list_selected_background
        {255, 255, 255, 255},  // list_item_text
        {255, 255, 255, 255},  // list_selected_item_text
        {39, 39, 39, 255},     // scroll_bar_thumb
        {106, 112, 212, 255},  // link_text
        {102, 152, 203, 255},  // link_hover
        {145, 112, 155, 255},  // link_visited
        {121, 142, 203, 255},  // link_active
        {50, 150, 255, 255},   // status_bar
        {46, 204, 64, 255},    // Success
        {255, 40, 54, 255},    // Failure
    }};

// The application's colors (Palette::current()), from any thread.
std::mutex& current_palette_lock() {
  static std::mutex value;
  return value;
}
std::optional<Palette>& current_palette() {
  static std::optional<Palette> value;
  return value;
}

using details::to_byte;

// Whether with_inverted_brightness() leaves the color of \a role as it is.
bool keeps_brightness(ColorRole role) {
  switch (role) {
    // the edges' light comes from the top left in dark colors, too
    case ColorRole::shine:
    case ColorRole::shadow:
    // colors with a meaning of their own
    case ColorRole::desktop:
    case ColorRole::success:
    case ColorRole::failure:
    // the accent's (with_accent())
    case ColorRole::status_bar:
    case ColorRole::control_highlight:
    case ColorRole::control_mark:
    case ColorRole::keyboard_navigation:
      return true;
    default:
      return false;
  }
}

// \a color with the opposite perceived brightness, its hue and alpha kept.
gfx::Color inverted_brightness(const gfx::Color& color) {
  const auto wanted =
      static_cast<std::uint8_t>(255 - details::perceived_brightness(color));
  details::HslColor hsl = details::HslColor::from_rgb(color);
  // The perceived brightness grows with the lightness, but not evenly, and
  // differently for each hue: the lightness is searched for. The lightness of
  // HSL alone does not do: Haiku's yellow tab has 0.5 and would stay as bright
  // under a text that turned white.
  float below = 0.0F;
  float reached = 1.0F;
  constexpr int steps = 16;  // far finer than the 256 values of a component
  for (int step = 0; step < steps; step++) {
    hsl.lightness = (below + reached) / 2;
    if (details::perceived_brightness(hsl.to_rgb()) < wanted) {
      below = hsl.lightness;
    } else {
      reached = hsl.lightness;
    }
  }
  hsl.lightness = reached;
  gfx::Color result = hsl.to_rgb();
  result.a = color.a;
  return result;
}

}  // namespace

const Palette& Palette::light() {
  static const Palette light = [] {
    Palette palette;
    for (std::size_t i = 0; i < color_role_count; i++) {
      const auto& c = default_colors.at(i);
      palette.colors_.at(i) = gfx::Color::from_rgba8(c[0], c[1], c[2], c[3]);
    }
    return palette;
  }();
  return light;
}

const Palette& Palette::dark() {
  static const Palette dark = [] {
    Palette palette;
    for (std::size_t i = 0; i < color_role_count; i++) {
      const auto& c = dark_colors.at(i);
      palette.colors_.at(i) = gfx::Color::from_rgba8(c[0], c[1], c[2], c[3]);
    }
    return palette;
  }();
  return dark;
}

Palette Palette::current() {
  const std::scoped_lock lock(current_palette_lock());
  return current_palette().value_or(light());
}

void Palette::set_current(const Palette& palette) {
  {
    const std::scoped_lock lock(current_palette_lock());
    if (current_palette().value_or(light()) == palette) {
      return;
    }
    current_palette() = palette;
  }
  // every window draws anew in the new colors (B_COLORS_UPDATED)
  details::tell_colors_changed();
}

bool Palette::is_dark() const {
  // Haiku's rgb_color::IsDark() of the panel background
  return details::perceived_brightness(get(ColorRole::panel_background)) <= 127;
}

Palette Palette::with_accent(const gfx::Color& accent) const {
  // Haiku's ColorsView::_SetColor() of B_STATUS_BAR_COLOR with the secondary
  // colors picked automatically (src/preferences/appearance/ColorsView.cpp)
  Palette result = *this;
  // NewGUI: an accent with a component that is not a number derives nothing
  const std::optional<gfx::Color> normalized = accent.normalized();
  if (!normalized.has_value()) {
    return result;
  }
  result.set(ColorRole::status_bar, *normalized);
  const details::HslColor status_color_hsl =
      details::HslColor::from_rgb(*normalized);

  details::HslColor control_highlight = status_color_hsl;
  control_highlight.saturation =
      std::max(0.2F, control_highlight.saturation / 2.F);
  result.set(ColorRole::control_highlight, control_highlight.to_rgb());

  details::HslColor control_mark = status_color_hsl;
  control_mark.saturation = std::max(0.2F, control_mark.saturation * 0.67F);
  control_mark.lightness = std::max(0.25F, control_mark.lightness * 0.55F);
  result.set(ColorRole::control_mark, control_mark.to_rgb());

  details::HslColor keyboard_nav_hsl = status_color_hsl;
  keyboard_nav_hsl.lightness =
      std::max(0.2F, keyboard_nav_hsl.lightness * 0.75F);
  const gfx::Color keyboard_nav = keyboard_nav_hsl.to_rgb();
  // Use primary color channel only.
  const std::uint8_t red = to_byte(keyboard_nav.r);
  const std::uint8_t green = to_byte(keyboard_nav.g);
  const std::uint8_t blue = to_byte(keyboard_nav.b);
  if (blue >= std::max(red, green)) {
    result.set(ColorRole::keyboard_navigation,
               gfx::Color::from_rgba8(0, 0, blue, 255));
  } else if (red >= std::max(green, blue)) {
    result.set(ColorRole::keyboard_navigation,
               gfx::Color::from_rgba8(red, 0, 0, 255));
  } else {
    result.set(ColorRole::keyboard_navigation,
               gfx::Color::from_rgba8(0, green, 0, 255));
  }
  return result;
}

Palette Palette::with_inverted_brightness() const {
  Palette result = *this;
  for (std::size_t i = 0; i < color_role_count; i++) {
    const auto role = static_cast<ColorRole>(i);
    if (!keeps_brightness(role)) {
      result.set(role, inverted_brightness(get(role)));
    }
  }
  return result;
}

// NewGUI: a role out of range (only a cast makes one) is a programming
// error, asserted and ignored (ADR-138); .at() threw across the API (API
// consistency analysis 2026-12-16T15-02-14, finding 44)
gfx::Color Palette::get(ColorRole which) const {
  const auto index = static_cast<std::size_t>(which);
  assert(index < colors_.size() && "Palette::get() with an unknown role");
  // checked first, so .at() never throws
  return index < colors_.size() ? colors_.at(index) : gfx::Color{};
}

void Palette::set(ColorRole which, const gfx::Color& color) {
  const auto index = static_cast<std::size_t>(which);
  assert(index < colors_.size() && "Palette::set() with an unknown role");
  // NewGUI: only a color enters (ADR-138): its components are clamped, and
  // one that is not a number, which has no nearest value, keeps the old
  // color. The looks turn these colors into bytes.
  const std::optional<gfx::Color> normalized = color.normalized();
  if (index < colors_.size() && normalized.has_value()) {
    colors_.at(index) = *normalized;
  }
}

gfx::Color tint_color(const gfx::Color& color, float tint) {
  // Haiku's tint_color(), src/kits/interface/InterfaceDefs.cpp:
  //   LIGHTEN(x) ((uint8)(255.0f - (255.0f - x) * tint))
  //   DARKEN(x)  ((uint8)(x * (2 - tint)))
  // NewGUI: a tint that is not a number tints nothing. An infinite tint
  // times 0 is not a number either; it counts as 0, as its conversion to an
  // integer is undefined (std::clamp() passes NaN on).
  const float factor = std::isnan(tint) ? no_tint : tint;
  const auto tinted = [factor](float component) {
    const float x = to_byte(component);
    const float value =
        factor < 1.0F ? 255.0F - ((255.0F - x) * factor) : x * (2 - factor);
    const float clamped = value > 0.0F ? std::min(value, 255.0F) : 0.0F;
    return static_cast<std::uint8_t>(clamped);
  };
  return gfx::Color::from_rgba8(tinted(color.r), tinted(color.g),
                                tinted(color.b), to_byte(color.a));
}

}  // namespace ngui::look
