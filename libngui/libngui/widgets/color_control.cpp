// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Alexandre Deckner <alex@zappotek.com>
// SPDX-FileContributor: Jérôme Duval
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Stefano Ceccherini <burton666@libero.it>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/ColorControl.cpp (commit
// b1d497bb69), without archiving and the offscreen bitmap; the system
// palette from headers/private/interface/Palette.h and its nearest-color
// search from src/servers/app/SystemPalette.cpp. NewGUI: half-open
// rectangles and pixel counts (Haiku's inclusive right and bottom edges
// are one less); the palette mode is a choice (set_palette_mode()), not the
// screen's color space; labels in English (the kit ships no catalog of its
// own texts).

#include <libngui/widgets/color_control.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/hex_color.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/private/view_text.hpp>
#include <libngui/widgets/private/window_focus.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

constexpr std::uint32_t msg_color_entered = four_char_code("_CCE");
constexpr float min_cell_size = 6.0F;
// NewGUI: the largest cell, so that the preferred size stays finite and
// far below what a window can be (64 columns of it are 65536 pixels)
constexpr float max_cell_size = 1024.0F;
constexpr float selector_pen_size = 2.0F;
constexpr float selector_size = 4.0F;
constexpr float selector_h_spacing = 2.0F;
constexpr float text_fields_h_spacing = 6.0F;
constexpr float default_font_size = 12.0F;
constexpr float bevel_spacing = 2.0F;
constexpr std::uint32_t ramp_count = 4;

using Rgb = std::array<std::uint8_t, 3>;

// Whether \a layout is an enumerator; a cast can make one that is not.
bool is_layout(ColorControlLayout layout) {
  switch (layout) {
    case ColorControlLayout::cells4x64:
    case ColorControlLayout::cells8x32:
    case ColorControlLayout::cells16x16:
    case ColorControlLayout::cells32x8:
    case ColorControlLayout::cells64x4:
      return true;
  }
  // a value outside the enumeration, only possible through a cast
  return false;
}

// Haiku's kSystemPalette (headers/private/interface/Palette.h).
constexpr std::array<Rgb, 256> system_palette = {{
    {0, 0, 0},       {8, 8, 8},       {16, 16, 16},    {24, 24, 24},
    {32, 32, 32},    {40, 40, 40},    {48, 48, 48},    {56, 56, 56},
    {64, 64, 64},    {72, 72, 72},    {80, 80, 80},    {88, 88, 88},
    {96, 96, 96},    {104, 104, 104}, {112, 112, 112}, {120, 120, 120},
    {128, 128, 128}, {136, 136, 136}, {144, 144, 144}, {152, 152, 152},
    {160, 160, 160}, {168, 168, 168}, {176, 176, 176}, {184, 184, 184},
    {192, 192, 192}, {200, 200, 200}, {208, 208, 208}, {216, 216, 216},
    {224, 224, 224}, {232, 232, 232}, {240, 240, 240}, {248, 248, 248},
    {0, 0, 255},     {0, 0, 229},     {0, 0, 204},     {0, 0, 179},
    {0, 0, 154},     {0, 0, 129},     {0, 0, 105},     {0, 0, 80},
    {0, 0, 55},      {0, 0, 30},      {255, 0, 0},     {228, 0, 0},
    {203, 0, 0},     {178, 0, 0},     {153, 0, 0},     {128, 0, 0},
    {105, 0, 0},     {80, 0, 0},      {55, 0, 0},      {30, 0, 0},
    {0, 255, 0},     {0, 228, 0},     {0, 203, 0},     {0, 178, 0},
    {0, 153, 0},     {0, 128, 0},     {0, 105, 0},     {0, 80, 0},
    {0, 55, 0},      {0, 30, 0},      {0, 152, 51},    {255, 255, 255},
    {203, 255, 255}, {203, 255, 203}, {203, 255, 152}, {203, 255, 102},
    {203, 255, 51},  {203, 255, 0},   {152, 255, 255}, {152, 255, 203},
    {152, 255, 152}, {152, 255, 102}, {152, 255, 51},  {152, 255, 0},
    {102, 255, 255}, {102, 255, 203}, {102, 255, 152}, {102, 255, 102},
    {102, 255, 51},  {102, 255, 0},   {51, 255, 255},  {51, 255, 203},
    {51, 255, 152},  {51, 255, 102},  {51, 255, 51},   {51, 255, 0},
    {255, 152, 255}, {255, 152, 203}, {255, 152, 152}, {255, 152, 102},
    {255, 152, 51},  {255, 152, 0},   {0, 102, 255},   {0, 102, 203},
    {203, 203, 255}, {203, 203, 203}, {203, 203, 152}, {203, 203, 102},
    {203, 203, 51},  {203, 203, 0},   {152, 203, 255}, {152, 203, 203},
    {152, 203, 152}, {152, 203, 102}, {152, 203, 51},  {152, 203, 0},
    {102, 203, 255}, {102, 203, 203}, {102, 203, 152}, {102, 203, 102},
    {102, 203, 51},  {102, 203, 0},   {51, 203, 255},  {51, 203, 203},
    {51, 203, 152},  {51, 203, 102},  {51, 203, 51},   {51, 203, 0},
    {255, 102, 255}, {255, 102, 203}, {255, 102, 152}, {255, 102, 102},
    {255, 102, 51},  {255, 102, 0},   {0, 102, 152},   {0, 102, 102},
    {203, 152, 255}, {203, 152, 203}, {203, 152, 152}, {203, 152, 102},
    {203, 152, 51},  {203, 152, 0},   {152, 152, 255}, {152, 152, 203},
    {152, 152, 152}, {152, 152, 102}, {152, 152, 51},  {152, 152, 0},
    {102, 152, 255}, {102, 152, 203}, {102, 152, 152}, {102, 152, 102},
    {102, 152, 51},  {102, 152, 0},   {51, 152, 255},  {51, 152, 203},
    {51, 152, 152},  {51, 152, 102},  {51, 152, 51},   {51, 152, 0},
    {230, 134, 0},   {255, 51, 203},  {255, 51, 152},  {255, 51, 102},
    {255, 51, 51},   {255, 51, 0},    {0, 102, 51},    {0, 102, 0},
    {203, 102, 255}, {203, 102, 203}, {203, 102, 152}, {203, 102, 102},
    {203, 102, 51},  {203, 102, 0},   {152, 102, 255}, {152, 102, 203},
    {152, 102, 152}, {152, 102, 102}, {152, 102, 51},  {152, 102, 0},
    {102, 102, 255}, {102, 102, 203}, {102, 102, 152}, {102, 102, 102},
    {102, 102, 51},  {102, 102, 0},   {51, 102, 255},  {51, 102, 203},
    {51, 102, 152},  {51, 102, 102},  {51, 102, 51},   {51, 102, 0},
    {255, 0, 255},   {255, 0, 203},   {255, 0, 152},   {255, 0, 102},
    {255, 0, 51},    {255, 175, 19},  {0, 51, 255},    {0, 51, 203},
    {203, 51, 255},  {203, 51, 203},  {203, 51, 152},  {203, 51, 102},
    {203, 51, 51},   {203, 51, 0},    {152, 51, 255},  {152, 51, 203},
    {152, 51, 152},  {152, 51, 102},  {152, 51, 51},   {152, 51, 0},
    {102, 51, 255},  {102, 51, 203},  {102, 51, 152},  {102, 51, 102},
    {102, 51, 51},   {102, 51, 0},    {51, 51, 255},   {51, 51, 203},
    {51, 51, 152},   {51, 51, 102},   {51, 51, 51},    {51, 51, 0},
    {255, 203, 102}, {255, 203, 152}, {255, 203, 203}, {255, 203, 255},
    {0, 51, 152},    {0, 51, 102},    {0, 51, 51},     {0, 51, 0},
    {203, 0, 255},   {203, 0, 203},   {203, 0, 152},   {203, 0, 102},
    {203, 0, 51},    {255, 227, 70},  {152, 0, 255},   {152, 0, 203},
    {152, 0, 152},   {152, 0, 102},   {152, 0, 51},    {152, 0, 0},
    {102, 0, 255},   {102, 0, 203},   {102, 0, 152},   {102, 0, 102},
    {102, 0, 51},    {102, 0, 0},     {51, 0, 255},    {51, 0, 203},
    {51, 0, 152},    {51, 0, 102},    {51, 0, 51},     {51, 0, 0},
    {255, 203, 51},  {255, 203, 0},   {255, 255, 0},   {255, 255, 51},
    {255, 255, 102}, {255, 255, 152}, {255, 255, 203}, {255, 255, 255},
}};

std::uint8_t component(float value) {
  return static_cast<std::uint8_t>(
      std::lround(std::clamp(value, 0.0F, 1.0F) * 255));
}

Rgb to_rgb(const gfx::Color& color) {
  return {component(color.r), component(color.g), component(color.b)};
}

gfx::Color to_color(const Rgb& rgb) {
  return gfx::Color::from_rgba8(rgb[0], rgb[1], rgb[2]);
}

Rgb from_value(std::int32_t value) {
  const auto bits = static_cast<std::uint32_t>(value);
  return {static_cast<std::uint8_t>((bits & 0xFF000000U) >> 24),
          static_cast<std::uint8_t>((bits & 0x00FF0000U) >> 16),
          static_cast<std::uint8_t>((bits & 0x0000FF00U) >> 8)};
}

std::int32_t to_value(const Rgb& rgb) {
  return static_cast<std::int32_t>((static_cast<std::uint32_t>(rgb[0]) << 24) |
                                   (static_cast<std::uint32_t>(rgb[1]) << 16) |
                                   (static_cast<std::uint32_t>(rgb[2]) << 8));
}

// Haiku's color_distance(): a metric according to psycho-visual tests.
std::uint32_t color_distance(const Rgb& a, const Rgb& b) {
  const int rd = static_cast<int>(a[0]) - static_cast<int>(b[0]);
  const int gd = static_cast<int>(a[1]) - static_cast<int>(b[1]);
  const int bd = static_cast<int>(a[2]) - static_cast<int>(b[2]);
  const int rmean = (static_cast<int>(a[0]) + static_cast<int>(b[0])) / 2;
  return static_cast<std::uint32_t>((((512 + rmean) * rd * rd) >> 8) +
                                    (4 * gd * gd) +
                                    (((767 - rmean) * bd * bd) >> 8));
}

// Whether the key being handled by \a window repeats long enough to step
// faster.
bool is_fast_key_repeat(const Window* window) {
  if (window != nullptr) {
    const Message* message = window->current_message();
    if (message != nullptr && message->what == msg_key_down &&
        message->get_int32("be:key_repeat", 0) > 4) {
      return true;
    }
  }
  return false;
}

// The left arrow: one less, or five when \a go_faster, down to 0.
void decrease_component(std::uint8_t& c, bool go_faster) {
  if (go_faster && c >= 5) {
    c = static_cast<std::uint8_t>(c - 5);
  } else if (c > 0) {
    c--;
  }
}

// The right arrow: one more, or five when \a go_faster, up to 255.
void increase_component(std::uint8_t& c, bool go_faster) {
  if (go_faster && c <= 250) {
    c = static_cast<std::uint8_t>(c + 5);
  } else if (c < 255) {
    c++;
  }
}

// "#rrggbb" of \a rgb.
std::string hex(const Rgb& rgb) {
  return std::format("#{:02x}{:02x}{:02x}", rgb[0], rgb[1], rgb[2]);
}

}  // namespace

gfx::Color SystemPalette::color_for_index(std::uint8_t index) {
  return to_color(system_palette.at(index));
}

std::uint8_t SystemPalette::index_for_color(const gfx::Color& color) {
  // Haiku's index map: the color with 5 bits a component, then
  // FindClosestColor()
  Rgb rgb = to_rgb(color);
  for (std::uint8_t& component : rgb) {
    component = static_cast<std::uint8_t>(component & 0xf8);
  }

  std::uint8_t closest_index = 0;
  std::uint32_t closest_distance = UINT_MAX;
  for (std::size_t i = 0; i < system_palette.size(); i++) {
    const std::uint32_t distance = color_distance(rgb, system_palette.at(i));
    if (distance < closest_distance) {
      closest_index = static_cast<std::uint8_t>(i);
      closest_distance = distance;
    }
  }
  return closest_index;
}

ColorControl::ColorControl(gfx::Point left_top, ColorControlLayout layout,
                           float cell_size, std::string_view name,
                           std::unique_ptr<Message> message,
                           ResizingMode resizing_mode, ViewFlags flags)
    : Control(gfx::Rect{left_top.x, left_top.y, left_top.x, left_top.y}, name,
              {}, std::move(message), resizing_mode, flags) {
  init_data(layout, cell_size);
}

ColorControl::ColorControl(std::string_view name, ColorControlLayout layout,
                           float cell_size, std::unique_ptr<Message> message,
                           ViewFlags flags)
    : Control(name, {}, std::move(message), flags) {
  init_data(layout, cell_size);
}

void ColorControl::init_data(ColorControlLayout layout, float size) {
  // NewGUI: the palette mode is chosen with set_palette_mode() (Haiku: the
  // main screen's color space was B_CMAP8)
  palette_mode_ = false;

  // a layout that is no enumerator is a programming error (ADR-138):
  // asserted, and the control is made with the default layout instead of
  // dividing by its number of columns
  const bool known = is_layout(layout);
  assert(known && "a ColorControl with a layout outside the enumeration");
  if (!known) {
    layout = ColorControlLayout::cells32x8;
  }
  layout_ = layout;
  // the value of a layout is its number of columns
  columns_ = std::to_underlying(layout);
  rows_ = 256 / columns_;

  apply_cell_size(size);

  selected_palette_color_index_ = -1;
  focused_ramp_ = !palette_mode_ && is_focus() ? 1 : -1;
  clicked_ramp_ = -1;

  const char* red = "Red:";
  const char* green = "Green:";
  const char* blue = "Blue:";

  const text::TextSystem& text = text::TextSystem::get_default();
  const auto width = [this, &text](std::string_view string) {
    return details::ViewText::width(own_font(), text, string);
  };
  const float label_width =
      std::max({width(red), width(green), width(blue)}) + text_fields_h_spacing;
  const text::FontHeight font_height =
      details::ViewText::height(own_font(), text);
  const float label_height = font_height.ascent + font_height.descent;
  // enough room for 3 digits plus 3 digits of padding; NewGUI: pixel
  // counts
  gfx::Rect text_rect{0, 0, label_width + width("999999") + 1,
                      label_height + 1};

  const auto field = [&](std::string_view field_name, std::string_view label) {
    auto made = std::make_unique<TextField>(
        text_rect, field_name, label, "0",
        std::make_unique<Message>(msg_color_entered), follow_left_top,
        ViewFlag::will_draw | ViewFlag::navigable);
    made->set_divider(label_width);
    // digits only (Haiku: the bytes 0 to 255 without the digits, which
    // as code points would leave everything from U+0100 on)
    made->text_view()->disallow_chars(0, 0x10FFFF);
    made->text_view()->allow_chars('0', '9');
    made->text_view()->set_max_bytes(3);
    // right align rgb values so that they line up
    made->set_alignment(layout::HorizontalAlignment::left,
                        layout::HorizontalAlignment::right);
    return dynamic_cast<TextField*>(add_child(std::move(made)));
  };

  red_text_ = field("_red", red);
  text_rect.offset_by(0, text_rect_offset());
  green_text_ = field("_green", green);
  text_rect.offset_by(0, text_rect_offset());
  blue_text_ = field("_blue", blue);

  // NewGUI: the labels draw in the panel text color already

  ColorControl::resize_to_preferred();
}

void ColorControl::layout_view() {
  // NewGUI: Haiku's inclusive right and bottom edge, plus one
  palette_frame_ = {0, 0, (static_cast<float>(columns_) * cell_size_) + 1,
                    (static_cast<float>(rows_) * cell_size_) + 1};
  palette_frame_.offset_by(bevel_spacing, bevel_spacing);
  if (!palette_mode_) {
    // Reduce the inner space by 1 pixel so that the frame
    // is exactly rows * cellsize pixels in height
    palette_frame_.y1 -= 1;
  }

  const float ramp_height = static_cast<float>(rows_) * cell_size_ / ramp_count;
  float offset = text_rect_offset();
  float y = 0;
  // Haiku's inclusive heights: one less
  const float text_height = red_text_->frame().height() - 1;
  if (ramp_height > text_height) {
    // there is enough room to fit ramp_count labels,
    // shift text controls down by one ramp
    offset = ramp_height;
    y = std::floor(offset + ((offset - text_height) / 2));
  }

  const gfx::Rect rect = palette_frame();
  const float x = rect.x1 - 1 + text_fields_h_spacing;
  red_text_->move_to({x, y});

  y += offset;
  green_text_->move_to({x, y});

  y += offset;
  blue_text_->move_to({x, y});
}

void ColorControl::set_value(std::int32_t value) {
  // NewGUI: only the color's bytes, as ColorWell keeps them (API
  // consistency analysis 2026-12-16T15-02-14, finding 72)
  value = static_cast<std::int32_t>(static_cast<std::uint32_t>(value) &
                                    0xFFFFFF00U);
  const Rgb c1 = from_value(this->value());
  Rgb c2 = from_value(value);

  if (palette_mode_) {
    // The palette has some colors at two indexes, and index_for_color()
    // finds the first: a value whose color the selected index already has
    // keeps that index, so a click on the second one stays there.
    if (selected_palette_color_index_ == -1 ||
        system_palette.at(
            static_cast<std::size_t>(selected_palette_color_index_)) != c2) {
      // here SetValue hasn't been called by mouse tracking
      selected_palette_color_index_ =
          SystemPalette::index_for_color(to_color(c2));
    }

    c2 = system_palette.at(
        static_cast<std::size_t>(selected_palette_color_index_));
    invalidate();
  } else if (c1 != c2) {
    invalidate();
  }

  // Set the value here, since TextField will trigger
  // window()->update_if_needed() which will cause us to draw the indicators
  // at the old offset.
  if (this->value() != value) {
    Control::set_value_no_update(value);
  }

  // the textcontrols have to be updated even when the color
  // hasn't changed since the value is clamped upstream
  // and the textcontrols would still show the unclamped value
  red_text_->set_text(std::to_string(c2[0]));
  green_text_->set_text(std::to_string(c2[1]));
  blue_text_->set_text(std::to_string(c2[2]));
}

void ColorControl::set_color(const gfx::Color& color) {
  set_value(to_value(to_rgb(color)));
}

gfx::Color ColorControl::color() const { return to_color(from_value(value())); }

void ColorControl::set_enabled(bool enabled) {
  Control::set_enabled(enabled);

  red_text_->set_enabled(enabled);
  green_text_->set_enabled(enabled);
  blue_text_->set_enabled(enabled);
}

void ColorControl::attached_to_window() {
  Control::attached_to_window();

  adopt_parent_colors();

  (void)red_text_->set_target(this);
  (void)green_text_->set_target(this);
  (void)blue_text_->set_target(this);
}

void ColorControl::message_received(Message* message) {
  if (message->was_dropped() && is_enabled()) {
    // NewGUI: a field of TypeCode::color (Haiku: B_RGB_COLOR_TYPE)
    const std::vector<FieldInfo> colors = message->fields(TypeCode::color);
    if (!colors.empty()) {
      if (const auto color = message->find_color(colors.front().name)) {
        set_color(*color);
        // an override may destroy the control (ADR-150)
        const ngui::details::ViewWatch watch(this);
        (void)invoke(message);
        if (watch.destroyed()) {
          return;
        }
      }
    }
  }

  switch (message->what) {
    case msg_color_entered: {
      const auto component = [](TextField* field) {
        const std::string text(field->text());
        return static_cast<std::uint8_t>(
            std::clamp<long>(std::strtol(text.c_str(), nullptr, 10), 0, 255));
      };
      set_value(to_value({component(red_text_), component(green_text_),
                          component(blue_text_)}));
      (void)invoke();
      break;
    }

      // NewGUI: no B_SCREEN_CHANGED, the palette mode is a choice

    default:
      Control::message_received(message);
      break;
  }
}

void ColorControl::draw(look::DrawContext& context) {
  // NewGUI: no offscreen bitmap
  draw_color_area(context);
  draw_selectors(context);
}

void ColorControl::draw_color_area(look::DrawContext& context) {
  gfx::Rect rect = palette_frame();

  const bool enabled = is_enabled();
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color darken1 = look::tint_color(base, look::darken1_tint);

  look::ControlStateFlags flags;
  if (!enabled) {
    flags |= look::ControlState::disabled;
  }
  if (details::has_active_focus(*this)) {
    flags |= look::ControlState::focused;
  }

  look().draw_text_control_border(context, rect, base, flags);

  gfx::Canvas& canvas = context.canvas;
  if (palette_mode_) {
    // grid
    const gfx::Paint grid{.color = enabled ? darken1 : base};
    for (int xi = 0; xi < columns_ + 1; xi++) {
      const float x = palette_frame_.x0 + (static_cast<float>(xi) * cell_size_);
      canvas.fill_rect({x, palette_frame_.y0, x + 1, palette_frame_.y1}, grid);
    }
    for (int yi = 0; yi < rows_ + 1; yi++) {
      const float y = palette_frame_.y0 + (static_cast<float>(yi) * cell_size_);
      canvas.fill_rect({palette_frame_.x0, y, palette_frame_.x1, y + 1}, grid);
    }

    // colors
    for (int col = 0; col < columns_; col++) {
      for (int row = 0; row < rows_; row++) {
        // A valid index in int.
        // NOLINTBEGIN(bugprone-misplaced-widening-cast)
        const auto color_index =
            static_cast<std::size_t>((row * columns_) + col);
        // NOLINTEND(bugprone-misplaced-widening-cast)
        const float x =
            palette_frame_.x0 + (static_cast<float>(col) * cell_size_);
        const float y =
            palette_frame_.y0 + (static_cast<float>(row) * cell_size_);
        canvas.fill_rect(
            {x + 1, y + 1, x + cell_size_, y + cell_size_},
            gfx::Paint{.color = to_color(system_palette.at(color_index))});
      }
    }
  } else {
    Rgb white = {255, 255, 255};
    Rgb red = {255, 0, 0};
    Rgb green = {0, 255, 0};
    Rgb blue = {0, 0, 255};
    Rgb comp_color = {0, 0, 0};
    if (!enabled) {
      comp_color = {156, 156, 156};
      red[0] = green[1] = blue[2] = 70;
      white = {70, 70, 70};
    }

    draw_color_ramp(context, ramp_frame(0), white, comp_color);
    draw_color_ramp(context, ramp_frame(1), red, comp_color);
    draw_color_ramp(context, ramp_frame(2), green, comp_color);
    draw_color_ramp(context, ramp_frame(3), blue, comp_color);
  }
}

void ColorControl::draw_selectors(look::DrawContext& context) {
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color lightenmax = look::tint_color(base, look::lighten_max_tint);
  gfx::Canvas& canvas = context.canvas;

  if (palette_mode_) {
    if (selected_palette_color_index_ != -1) {
      canvas.stroke_rect(palette_selector_frame(static_cast<std::uint8_t>(
                             selected_palette_color_index_)),
                         gfx::Paint{.color = lightenmax});
    }
  } else {
    const Rgb color = from_value(value());
    const gfx::Color white{1, 1, 1, 1};
    const gfx::Color black{0, 0, 0, 1};
    // NewGUI: an ellipse of radius r around Haiku's center pixel
    const auto ring = [&canvas](gfx::Point center, float radius, float pen,
                                const gfx::Color& c) {
      const gfx::Point middle{center.x + 0.5F, center.y + 0.5F};
      canvas.stroke_arc({middle.x - radius, middle.y - radius,
                         middle.x + radius, middle.y + radius},
                        0, 360, gfx::Paint{.color = c, .stroke_width = pen});
    };

    for (int i = 1; i < 4; i++) {
      const gfx::Point center =
          selector_position(ramp_frame(static_cast<std::uint8_t>(i)),
                            color.at(static_cast<std::size_t>(i - 1)));
      ring(center, selector_size / 2, selector_pen_size, white);
      ring(center, selector_size, selector_pen_size / 2, black);
      if (i == focused_ramp_) {
        ring(center, selector_size / 2, selector_pen_size / 2, black);
      }
    }
  }
}

void ColorControl::draw_color_ramp(look::DrawContext& context, gfx::Rect rect,
                                   const Rgb& base_color,
                                   const Rgb& comp_color) {
  // NewGUI: one column per pixel of the half-open rectangle
  const float width = rect.width();
  Rgb color = from_value(value());

  for (int column = 0; static_cast<float>(column) < width; column++) {
    const auto i = static_cast<float>(column);
    const auto shade = [i, width](std::uint8_t comp) {
      return static_cast<std::uint8_t>(
          static_cast<std::uint8_t>(i * 255 / width) + comp);
    };
    if (base_color[0] == 255) {
      color[0] = shade(comp_color[0]);
    }
    if (base_color[1] == 255) {
      color[1] = shade(comp_color[1]);
    }
    if (base_color[2] == 255) {
      color[2] = shade(comp_color[2]);
    }

    context.canvas.fill_rect({rect.x0 + i, rect.y0, rect.x0 + i + 1, rect.y1},
                             gfx::Paint{.color = to_color(color)});
  }
}

gfx::Point ColorControl::selector_position(const gfx::Rect& ramp_rect,
                                           std::uint8_t shade) {
  const float radius = (selector_size / 2) + (selector_pen_size / 2);

  // Haiku's inclusive width: one less
  return {
      ramp_rect.x0 + selector_h_spacing + radius +
          (static_cast<float>(shade) *
           (ramp_rect.width() - 1 - (2 * (selector_h_spacing + radius))) / 255),
      ramp_rect.y0 + (ramp_rect.height() / 2)};
}

gfx::Rect ColorControl::palette_frame() const {
  return palette_frame_.inset_by_copy(-bevel_spacing, -bevel_spacing);
}

gfx::Rect ColorControl::ramp_frame(std::uint8_t ramp_index) const {
  const float ramp_height = static_cast<float>(rows_) * cell_size_ / ramp_count;

  return {
      palette_frame_.x0,
      palette_frame_.y0 + (static_cast<float>(ramp_index) * ramp_height),
      palette_frame_.x1,
      palette_frame_.y0 + (static_cast<float>(ramp_index + 1) * ramp_height)};
}

void ColorControl::apply_cell_size(float size) {
  // in this order: NaN fails the comparison of std::max() and gives the
  // minimum
  cell_size_ = std::min(
      max_cell_size,
      std::max(min_cell_size, std::ceil(size * text::Font::plain().size() /
                                        default_font_size)));
}

float ColorControl::text_rect_offset() {
  // Haiku's inclusive heights: one less
  return std::max(red_text_->bounds().height() - 1,
                  std::ceil((palette_frame().height() - 1) / 3));
}

gfx::Rect ColorControl::palette_selector_frame(std::uint8_t color_index) const {
  // NOLINTNEXTLINE(bugprone-integer-division): the whole row
  const auto row = static_cast<float>(color_index / columns_);
  const auto column = static_cast<float>(color_index % columns_);
  const float x = palette_frame_.x0 + (column * cell_size_);
  const float y = palette_frame_.y0 + (row * cell_size_);
  // NewGUI: Haiku's inclusive x + fCellSize, plus one
  return {x, y, x + cell_size_ + 1, y + cell_size_ + 1};
}

std::uint8_t ColorControl::shade_at(gfx::Point where) const {
  const gfx::Rect ramp = ramp_frame(0);
  // Haiku's inclusive width: one less
  return static_cast<std::uint8_t>(
      std::clamp((where.x - ramp.x0) * 255 / (ramp.width() - 1), 0.0F, 255.0F));
}

void ColorControl::choose_palette_cell(gfx::Point where) {
  // NewGUI: within the cells; the frame's right and bottom border pixel
  // belong to the last column and row (Haiku took the next row's first
  // cell for the right border)
  const int col =
      std::clamp(static_cast<int>((where.x - palette_frame_.x0) / cell_size_),
                 0, static_cast<int>(columns_) - 1);
  const int row =
      std::clamp(static_cast<int>((where.y - palette_frame_.y0) / cell_size_),
                 0, static_cast<int>(rows_) - 1);
  const int color_index = (row * static_cast<int>(columns_)) + col;
  if (color_index >= 0 && color_index < 256) {
    selected_palette_color_index_ = static_cast<std::int16_t>(color_index);
    set_value(
        to_value(system_palette.at(static_cast<std::size_t>(color_index))));
  }
}

void ColorControl::set_cell_size(float size) {
  // NewGUI: NaN keeps the size (ADR-138)
  if (std::isnan(size)) {
    return;
  }
  apply_cell_size(size);
  resize_to_preferred();
}

float ColorControl::cell_size() const { return cell_size_; }

void ColorControl::set_layout(ColorControlLayout layout) {
  // a layout that is no enumerator is a programming error (ADR-138):
  // asserted and ignored, instead of a division by its number of columns
  const bool known = is_layout(layout);
  assert(known && "set_layout() with a layout outside the enumeration");
  if (!known) {
    return;
  }
  layout_ = layout;
  // the value of a layout is its number of columns
  columns_ = std::to_underlying(layout);
  rows_ = 256 / columns_;

  resize_to_preferred();
  invalidate();
}

ColorControlLayout ColorControl::layout() const { return layout_; }

void ColorControl::set_palette_mode(bool palette) {
  if (palette == palette_mode_) {
    return;
  }

  palette_mode_ = palette;
  selected_palette_color_index_ = -1;
  focused_ramp_ = !palette_mode_ && is_focus() ? 1 : -1;
  clicked_ramp_ = -1;

  // the cell of the value
  set_value(value());
  resize_to_preferred();
  invalidate();
}

bool ColorControl::is_palette_mode() const { return palette_mode_; }

void ColorControl::key_down(std::string_view bytes) {
  // NewGUI: a disabled control takes no input, by key as little as by
  // mouse; Haiku stepped the color and invoked
  if (is_enabled() && is_focus() && !palette_mode_ && bytes.size() == 1) {
    Rgb color = from_value(value());

    const bool go_faster = is_fast_key_repeat(window());
    const auto component = [&color, this]() -> std::uint8_t* {
      if (focused_ramp_ >= 1 && focused_ramp_ <= 3) {
        return &color.at(static_cast<std::size_t>(focused_ramp_ - 1));
      }
      return nullptr;
    };

    switch (bytes[0]) {
      case keys::up_arrow:
        focused_ramp_--;
        if (focused_ramp_ < 1) {
          focused_ramp_ = 3;
        }
        invalidate();
        return;

      case keys::down_arrow:
        focused_ramp_++;
        if (focused_ramp_ > 3) {
          focused_ramp_ = 1;
        }
        invalidate();
        return;

      case keys::left_arrow:
        if (std::uint8_t* c = component()) {
          decrease_component(*c, go_faster);
        }
        set_value(to_value(color));
        (void)invoke();
        return;

      case keys::right_arrow:
        if (std::uint8_t* c = component()) {
          increase_component(*c, go_faster);
        }
        set_value(to_value(color));
        (void)invoke();
        return;

      default:
        break;
    }
  }

  // NewGUI: past Control::key_down(), whose Space and Enter would make the
  // value 0 or 1
  // NOLINTNEXTLINE(bugprone-parent-virtual-call): past Control, see above
  View::key_down(bytes);
}

void ColorControl::mouse_up(gfx::Point /* where*/) {
  clicked_ramp_ = -1;
  // NewGUI: the message once, at the end of the drag, if it changed the
  // value (ADR-140; Haiku invoked on every press and move)
  const bool changed = is_tracking() && value() != value_at_press_;
  set_tracking(false);
  // last: an override may destroy the control (ADR-150)
  if (changed) {
    (void)invoke();
  }
}

void ColorControl::set_modification_message(std::unique_ptr<Message> message) {
  modification_message_ = std::move(message);
}

Message* ColorControl::modification_message() {
  return modification_message_.get();
}

const Message* ColorControl::modification_message() const {
  return modification_message_.get();
}

void ColorControl::notify_modification(std::int32_t before) {
  if (value() != before && modification_message_ != nullptr) {
    (void)invoke(modification_message_.get());
  }
}

void ColorControl::mouse_down(gfx::Point where) {
  if (!is_enabled()) {
    return;
  }
  if (!palette_frame_.contains(where)) {
    return;
  }

  value_at_press_ = value();
  if (palette_mode_) {
    choose_palette_cell(where);
  } else {
    Rgb color = from_value(value());

    const std::uint8_t shade = shade_at(where);

    if (ramp_frame(0).contains(where)) {
      color = {shade, shade, shade};
      clicked_ramp_ = 0;
    } else if (ramp_frame(1).contains(where)) {
      color[0] = shade;
      clicked_ramp_ = 1;
    } else if (ramp_frame(2).contains(where)) {
      color[1] = shade;
      clicked_ramp_ = 2;
    } else if (ramp_frame(3).contains(where)) {
      color[2] = shade;
      clicked_ramp_ = 3;
    }

    set_value(to_value(color));
  }

  // it invokes, and an override may destroy the control (ADR-150)
  const ngui::details::ViewWatch watch(this);
  notify_modification(value_at_press_);
  if (watch.destroyed()) {
    return;
  }

  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
}

void ColorControl::mouse_moved(gfx::Point where, MouseTransit /* transit*/,
                               const Message* /* dragged*/) {
  // NewGUI: a control disabled during the drag keeps its color, as
  // ChannelSlider does
  if (!is_enabled() || !is_tracking()) {
    return;
  }

  const std::int32_t before = value();
  if (palette_mode_ && palette_frame_.contains(where)) {
    choose_palette_cell(where);
  } else {
    if (clicked_ramp_ < 0 || clicked_ramp_ > 3) {
      return;
    }

    Rgb color = from_value(value());

    const std::uint8_t shade = shade_at(where);

    if (clicked_ramp_ == 0) {
      color = {shade, shade, shade};
    } else {
      color.at(static_cast<std::size_t>(clicked_ramp_ - 1)) = shade;
    }

    set_value(to_value(color));
  }

  notify_modification(before);
}

void ColorControl::cancel_press() { clicked_ramp_ = -1; }

void ColorControl::get_preferred_size(float* width, float* height) {
  // NewGUI: pixel counts from 0 (the palette frame begins there)
  const gfx::Rect rect = palette_frame();
  const float preferred_height = std::max(rect.y1, blue_text_->frame().y1);

  if (width != nullptr) {
    *width = rect.x1 - 1 + text_fields_h_spacing + red_text_->bounds().width();
  }

  if (height != nullptr) {
    *height = preferred_height;
  }
}

void ColorControl::resize_to_preferred() {
  layout_view();
  Control::resize_to_preferred();
}

void ColorControl::make_focus(bool focused) {
  focused_ramp_ = !palette_mode_ && focused ? 1 : -1;
  Control::make_focus(focused);
}

void ColorControl::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::color_well;
  info->value = hex(from_value(value()));
  info->actions.clear(accessibility::AccessibleAction::click);
  info->actions |= accessibility::AccessibleAction::focus;
  if (is_enabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> ColorControl::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (action == accessibility::AccessibleAction::focus) {
    make_focus(true);
    return {};
  }
  if (action != accessibility::AccessibleAction::set_value) {
    return Control::perform_accessible_action(action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the color control is disabled");
  }

  const auto value = data.find_string("value");
  const std::optional<gfx::Color> color =
      value.has_value() ? gfx::details::parse_hex_color(*value) : std::nullopt;
  if (!color.has_value()) {
    return failure(ErrorCode::invalid_argument,
                   "SetValue needs a \"value\" as #rrggbb");
  }
  set_color(*color);
  (void)invoke();
  return {};
}

}  // namespace ngui::widgets
