// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/look/private/shared_parts.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::look::details {

namespace {

// BAlignment::RelativeHorizontal() and RelativeVertical(); the unset and full
// values are Haiku's -1 and -2.
float relative_horizontal(const layout::Alignment& alignment) {
  switch (alignment.horizontal) {
    case layout::HorizontalAlignment::left:
      return 0;
    case layout::HorizontalAlignment::right:
      return 1;
    case layout::HorizontalAlignment::center:
      return 0.5F;
    case layout::HorizontalAlignment::unset:
      return -1;
    case layout::HorizontalAlignment::use_full_width:
      return -2;
  }
  return 0;
}

float relative_vertical(const layout::Alignment& alignment) {
  switch (alignment.vertical) {
    case layout::VerticalAlignment::top:
      return 0;
    case layout::VerticalAlignment::bottom:
      return 1;
    case layout::VerticalAlignment::middle:
      return 0.5F;
    case layout::VerticalAlignment::unset:
      return -1;
    case layout::VerticalAlignment::use_full_height:
      return -2;
  }
  return 0;
}

// The pixels that \a rect touches; none without a pixel. Kept within 2^30
// before the conversion, which would be undefined otherwise.
gfx::IntRect touched_pixels(const gfx::Rect& rect) {
  if (!has_pixels(rect)) {
    return {.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  }
  static constexpr auto limit = static_cast<float>(1 << 30);
  const auto edge = [](float value) {
    return static_cast<std::int32_t>(std::clamp(value, -limit, limit));
  };
  return {.x0 = edge(std::floor(rect.x0)),
          .y0 = edge(std::floor(rect.y0)),
          .x1 = edge(std::ceil(rect.x1)),
          .y1 = edge(std::ceil(rect.y1))};
}

// The background of the splitter \a whole on both sides of its \a dots.
void fill_around(gfx::Canvas& canvas, const gfx::Rect& whole,
                 const gfx::Rect& dots, const gfx::Color& color) {
  gfx::Region region(touched_pixels(whole));
  region.exclude(touched_pixels(dots));
  for (std::int32_t i = 0; i < region.count_rects(); i++) {
    canvas.fill_rect(region.rect_at(i).to_rect(), gfx::Paint{.color = color});
  }
}

}  // namespace

gfx::Color role_color(const DrawContext& context, ColorRole role) {
  return to_8_bits(context.palette.get(role));
}

std::int32_t hash_marks_along(const gfx::Rect& rect, std::int32_t count,
                              layout::Orientation orientation) {
  constexpr float most = 65536.0F;
  const float pixels =
      std::ceil(orientation == layout::Orientation::horizontal ? rect.width()
                                                               : rect.height());
  const auto limit = static_cast<std::int32_t>(pixels < most ? pixels : most);
  return std::max<std::int32_t>(std::min(count, limit), 2);
}

void draw_slider_bar_in_two(const ControlLook& look, DrawContext& context,
                            const gfx::Rect& rect, const gfx::Color& base,
                            const gfx::Color& left_fill_color,
                            const gfx::Color& right_fill_color,
                            float slider_scale, ControlStateFlags flags,
                            layout::Orientation orientation) {
  if (!has_pixels(rect)) {
    return;
  }

  // separate the bar in two sides
  gfx::Rect left_side = rect;
  gfx::Rect right_side = rect;
  if (orientation == layout::Orientation::horizontal) {
    const float position =
        std::floor(rect.x0 + 2 + ((rect.width() - 3) * slider_scale));
    left_side.x1 = position;
    right_side.x0 = position;
  } else {
    // the scale runs from the bottom up
    const float position = std::floor(static_cast<float>(
        rect.y0 + 2 + ((rect.height() - 3) * (1.0 - slider_scale))));
    left_side.y0 = position;
    right_side.y1 = position;
  }

  {
    const ClipScope clip(context.canvas, left_side);
    look.draw_slider_bar(context, rect, base, left_fill_color, flags,
                         orientation);
  }
  const ClipScope clip(context.canvas, right_side);
  look.draw_slider_bar(context, rect, base, right_fill_color, flags,
                       orientation);
}

gfx::Color splitter_background(const gfx::Color& base,
                               ControlStateFlags flags) {
  return flags.has_any(ControlState::clicked | ControlState::activated)
             ? tint_color(base, darken1_tint)
             : to_8_bits(base);
}

SplitterDots sunken_dots(const gfx::Color& background) {
  return {.background = background,
          .shadow = tint_color(background, 1.21F),
          .light = tint_color(background, 0.6F)};
}

void draw_dotted_splitter(const ControlLook& look, DrawContext& context,
                          gfx::Rect& rect, const gfx::Color& background,
                          const SplitterDots& dots,
                          layout::Orientation orientation,
                          ControlStateFlags flags, BorderFlags borders) {
  if (!has_pixels(rect)) {
    return;
  }

  // frame
  if (!borders.is_empty() && rect.width() > 4 && rect.height() > 4) {
    look.draw_raised_border(context, rect, background, flags, borders);
  }

  // the background beside the dots, which take two pixels in the middle
  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const gfx::Rect whole = rect;
  gfx::Rect middle = rect;
  if (is_horizontal && whole.width() > 3) {
    middle.x0 = std::floor(((whole.x0 + (whole.x1 - 1)) / 2) - 0.5F);
    middle.x1 = middle.x0 + 2;
    fill_around(context.canvas, whole, middle, background);
  } else if (!is_horizontal && whole.height() > 3) {
    middle.y0 = std::floor(((whole.y0 + (whole.y1 - 1)) / 2) - 0.5F);
    middle.y1 = middle.y0 + 2;
    fill_around(context.canvas, whole, middle, background);
  }
  rect = middle;

  // dots, three rows (columns) each: empty, shadow, light
  const float last = (is_horizontal ? rect.y1 : rect.x1) - 1;
  int row = 0;
  // from 2^24 on a float has no next whole number; adding 1 leaves the
  // position where it is, and the dots end there
  float drawn = -std::numeric_limits<float>::infinity();
  for (float at = is_horizontal ? rect.y0 : rect.x0; at <= last && at > drawn;
       at++) {  // NOLINT(bugprone-float-loop-counter): it ends, see above
    const gfx::Point first =
        is_horizontal ? gfx::Point{rect.x0, at} : gfx::Point{at, rect.y0};
    const gfx::Point second = is_horizontal ? gfx::Point{rect.x0 + 1, at}
                                            : gfx::Point{at, rect.y0 + 1};
    stroke_line(context.canvas, first, first,
                row == 1 ? dots.shadow : dots.background);
    stroke_line(context.canvas, second, second,
                row == 2 ? dots.light : dots.background);
    row = (row + 1) % 3;
    drawn = at;
  }
}

float frame_inset_for(FrameType frame_type, ControlStateFlags flags) {
  switch (frame_type) {
    case FrameType::button:
      return flags.has(ControlState::default_button) ? 5.0F : 2.0F;
    case FrameType::group:
    case FrameType::menu_field:
      return 3;
    case FrameType::scroll_view:
    case FrameType::text_control:
      return 2;
  }
  return 0;
}

Insets background_insets_for(BackgroundType background_type,
                             float indicator_width) {
  switch (background_type) {
    case BackgroundType::button:
    case BackgroundType::menu:
    case BackgroundType::menu_bar:
    case BackgroundType::menu_field:
    case BackgroundType::menu_item:
      return {.left = 1, .top = 1, .right = 1, .bottom = 1};
    case BackgroundType::button_with_pop_up:
      return {.left = 1, .top = 1, .right = 1 + indicator_width, .bottom = 1};
    case BackgroundType::horizontal_scroll_bar:
      return {.left = 2, .top = 0, .right = 1, .bottom = 0};
    case BackgroundType::vertical_scroll_bar:
      return {.left = 0, .top = 2, .right = 0, .bottom = 1};
  }
  return {};
}

float scroll_bar_width_for(float item_spacing) {
  // B_USE_CORNER_SPACING is ceilf(DefaultItemSpacing() * 1.272f)
  return std::max(std::ceil(item_spacing * 1.272F), 14.0F);
}

gfx::Point aligned_on(const gfx::Rect& rect, gfx::Size size,
                      const layout::Alignment& alignment) {
  return {rect.x0 + std::trunc((rect.width() - size.w) *
                               relative_horizontal(alignment)),
          rect.y0 + std::trunc((rect.height() - size.h) *
                               relative_vertical(alignment))};
}

gfx::Point aligned_in(const gfx::Rect& rect, gfx::Size size,
                      const layout::Alignment& alignment) {
  gfx::Point where = rect.left_top();
  const gfx::Point aligned = aligned_on(rect, size, alignment);
  if (size.w < rect.width() &&
      alignment.horizontal != layout::HorizontalAlignment::use_full_width) {
    where.x = aligned.x;
  }
  if (size.h < rect.height() &&
      alignment.vertical != layout::VerticalAlignment::use_full_height) {
    where.y = aligned.y;
  }
  return where;
}

gfx::Size icon_size(const gfx::Canvas& canvas, gfx::ImageHandle icon) {
  return canvas.images().logical_size(icon).value_or(gfx::Size{0, 0});
}

void draw_icon(gfx::Canvas& canvas, gfx::ImageHandle icon, gfx::Point where) {
  const gfx::Size size = icon_size(canvas, icon);
  const gfx::Size pixels =
      canvas.images().pixel_size(icon).value_or(gfx::Size{0, 0});
  if (size.w > 0 && size.h > 0) {
    canvas.draw_image(icon, {0, 0, pixels.w, pixels.h},
                      {where.x, where.y, where.x + size.w, where.y + size.h});
  }
}

LabelFont::LabelFont(const DrawContext& context)
    : text_(&context.text), font_(context.font) {}

text::FontHeight LabelFont::height() const {
  return font_ != nullptr ? text_->height(font_->spec())
                          : text_->height(text::FontRole::plain);
}

float LabelFont::string_width(std::string_view label) const {
  return font_ != nullptr ? text_->string_width(label, font_->spec())
                          : text_->string_width(label, text::FontRole::plain);
}

float LabelFont::size() const {
  return font_ != nullptr ? font_->spec().size
                          : text_->font_size(text::FontRole::plain);
}

std::string LabelFont::truncate(std::string_view label, float width,
                                text::TruncationMode mode) const {
  std::string shown =
      font_ != nullptr
          ? text_->truncate(label, width, mode, font_->spec())
          : text_->truncate(label, width, mode, text::FontRole::plain);
  text::TextSystem::report_truncation(label, shown);
  return shown;
}

float LabelFont::false_bold_width() const {
  return font_ != nullptr ? font_->spec().false_bold_width : 0.0F;
}

void LabelFont::draw(gfx::Canvas& canvas, std::string_view label,
                     gfx::Point where, const gfx::Color& color,
                     float false_bold_width) const {
  if (label.empty()) {
    return;
  }
  text::ShapedText shaped = font_ != nullptr
                                ? text_->shape(label, font_->spec())
                                : text_->shape(label, text::FontRole::plain);
  shaped.false_bold_width = false_bold_width;
  shaped.draw(canvas, where, gfx::Paint{.color = color});
}

gfx::Color draw_label_halo(DrawContext& context, const LabelFont& font,
                           std::string_view label, gfx::Point where,
                           const gfx::Color& base) {
  const auto draw = [&](gfx::Point at, gfx::Color color, int alpha,
                        float false_bold_width) {
    color.a = static_cast<float>(alpha) / 255.0F;
    font.draw(context.canvas, label, at, color, false_bold_width);
  };
  const gfx::Color black = gfx::Color::from_rgba8(0, 0, 0);
  const gfx::Color white = gfx::Color::from_rgba8(255, 255, 255);

  // enforce proper use of desktop label colors
  if (perceived_brightness(base) <=
      perceived_brightness(context.palette.get(ColorRole::desktop))) {
    draw(where, black, 30, 1);
    draw({where.x + 1, where.y + 1}, black, 200, 0);
    return white;
  }
  draw(where, white, 30, 2);
  draw(where, white, 65, 1);
  return black;
}

gfx::Color label_color(const DrawContext& context, ControlStateFlags flags,
                       const gfx::Color* text_color) {
  if (text_color != nullptr) {
    return to_8_bits(*text_color);
  }
  return role_color(context, flags.has(ControlState::is_control)
                                 ? ColorRole::control_text
                                 : ColorRole::panel_text);
}

LabelLayout lay_out_label(const gfx::Canvas& canvas, const LabelFont& font,
                          std::string_view label, gfx::ImageHandle icon,
                          const gfx::Rect& rect,
                          const layout::Alignment& alignment, float spacing,
                          text::TruncationMode mode) {
  // move text over to fit icon
  const gfx::Size icon_box =
      icon != 0 ? icon_size(canvas, icon) : gfx::Size{0, 0};
  const float text_offset = icon != 0 ? icon_box.w + spacing : 0;

  // truncate the label if necessary and get the width and height
  std::string shown = font.truncate(label, rect.width() - text_offset, mode);
  const float text_width = font.string_width(shown);
  const text::FontHeight font_height = font.height();
  const float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  const float height = std::max(icon_box.h, text_height);

  // handle alignment
  const gfx::Point start = aligned_on(
      rect, {text_offset + std::ceil(text_width), height}, alignment);
  return {.shown = std::move(shown),
          .width = text_width,
          .text = {start.x + text_offset,
                   start.y + std::ceil(font_height.ascent) +
                       std::ceil((height - text_height) / 2)},
          .icon = {start.x, start.y + std::ceil((height - icon_box.h) / 2)}};
}

}  // namespace ngui::look::details
