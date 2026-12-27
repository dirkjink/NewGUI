// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/look/control_look.hpp>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::look {

namespace {

// The radii of the four corners as a hook takes them.
gfx::Radii radii_of(float left_top, float right_top, float left_bottom,
                    float right_bottom) {
  return {
      .tl = left_top, .tr = right_top, .br = right_bottom, .bl = left_bottom};
}

}  // namespace

void ControlLook::draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    const gfx::Color& background,
                                    ControlStateFlags flags,
                                    BorderFlags borders) const {
  do_draw_button_frame(context, rect, std::nullopt, base, background, flags,
                       borders);
}

void ControlLook::draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                    float radius, const gfx::Color& base,
                                    const gfx::Color& background,
                                    ControlStateFlags flags,
                                    BorderFlags borders) const {
  do_draw_button_frame(context, rect, gfx::Radii::uniform(radius), base,
                       background, flags, borders);
}

void ControlLook::draw_button_frame(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, const gfx::Color& background,
    ControlStateFlags flags, BorderFlags borders) const {
  do_draw_button_frame(context, rect,
                       radii_of(left_top_radius, right_top_radius,
                                left_bottom_radius, right_bottom_radius),
                       base, background, flags, borders);
}

void ControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_background(context, rect, std::nullopt, base, flags, borders,
                            orientation);
}

void ControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, float radius, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_background(context, rect, gfx::Radii::uniform(radius), base,
                            flags, borders, orientation);
}

void ControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_background(context, rect,
                            radii_of(left_top_radius, right_top_radius,
                                     left_bottom_radius, right_bottom_radius),
                            base, flags, borders, orientation);
}

void ControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_with_pop_up_background(context, rect, std::nullopt, base,
                                        flags, borders, orientation);
}

void ControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, float radius, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_with_pop_up_background(context, rect,
                                        gfx::Radii::uniform(radius), base,
                                        flags, borders, orientation);
}

void ControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_with_pop_up_background(
      context, rect,
      radii_of(left_top_radius, right_top_radius, left_bottom_radius,
               right_bottom_radius),
      base, flags, borders, orientation);
}

void ControlLook::draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                                        const gfx::Color& base,
                                        const gfx::Color& background,
                                        ControlStateFlags flags,
                                        BorderFlags borders) const {
  do_draw_menu_field_frame(context, rect, std::nullopt, base, background, flags,
                           borders);
}

void ControlLook::draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                                        float radius, const gfx::Color& base,
                                        const gfx::Color& background,
                                        ControlStateFlags flags,
                                        BorderFlags borders) const {
  do_draw_menu_field_frame(context, rect, gfx::Radii::uniform(radius), base,
                           background, flags, borders);
}

void ControlLook::draw_menu_field_frame(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, const gfx::Color& background,
    ControlStateFlags flags, BorderFlags borders) const {
  do_draw_menu_field_frame(context, rect,
                           radii_of(left_top_radius, right_top_radius,
                                    left_bottom_radius, right_bottom_radius),
                           base, background, flags, borders);
}

void ControlLook::draw_menu_field_background(DrawContext& context,
                                             gfx::Rect& rect,
                                             const gfx::Color& base,
                                             bool popup_indicator,
                                             ControlStateFlags flags) const {
  do_draw_menu_field_background(context, rect, std::nullopt, base,
                                popup_indicator, flags);
}

void ControlLook::draw_menu_field_background(DrawContext& context,
                                             gfx::Rect& rect, float radius,
                                             const gfx::Color& base,
                                             bool popup_indicator,
                                             ControlStateFlags flags) const {
  do_draw_menu_field_background(context, rect, gfx::Radii::uniform(radius),
                                base, popup_indicator, flags);
}

void ControlLook::draw_menu_field_background(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, bool popup_indicator,
    ControlStateFlags flags) const {
  do_draw_menu_field_background(
      context, rect,
      radii_of(left_top_radius, right_top_radius, left_bottom_radius,
               right_bottom_radius),
      base, popup_indicator, flags);
}

void ControlLook::draw_menu_field_background(DrawContext& context,
                                             gfx::Rect& rect,
                                             const gfx::Color& base,
                                             ControlStateFlags flags,
                                             BorderFlags borders) const {
  do_draw_plain_menu_field_background(context, rect, base, flags, borders);
}

void ControlLook::draw_label(DrawContext& context, std::string_view label,
                             gfx::ImageHandle icon, gfx::Rect rect,
                             const gfx::Color& base, ControlStateFlags flags,
                             const gfx::Color* text_color) const {
  draw_label(context, label, icon, rect, base, flags, default_label_alignment(),
             text_color);
}

Insets ControlLook::frame_and_background_insets(const text::TextSystem& text,
                                                FrameType frame_type,
                                                BackgroundType background_type,
                                                ControlStateFlags flags) const {
  return frame_insets(text, frame_type, flags) +
         background_insets(text, background_type, flags);
}

std::unique_ptr<WindowDecorator> ControlLook::create_window_decorator(
    const text::TextSystem& /* text*/) const {
  return nullptr;
}

std::optional<Palette> ControlLook::colors(
    bool /* dark*/, const std::optional<gfx::Color>& /* accent*/) const {
  return std::nullopt;
}

std::optional<gfx::Color> ControlLook::group_background(
    const Palette& /* palette*/) const {
  return std::nullopt;
}

TabBarLayout ControlLook::tab_bar() const { return {}; }

std::optional<float> ControlLook::control_height(
    ControlKind /* kind*/, const text::TextSystem& /* text*/) const {
  return std::nullopt;
}

Insets ControlLook::text_control_insets(
    const text::TextSystem& /* text*/) const {
  // Haiku's BTextControl: frame_margin
  return {.left = 2, .top = 2, .right = 2, .bottom = 2};
}

bool ControlLook::has_scroll_bar_arrows() const { return true; }

void ControlLook::draw_tab_content_frame(DrawContext& context, gfx::Rect& rect,
                                         const gfx::Color& base,
                                         BorderFlags borders) const {
  draw_group_frame(context, rect, base, borders);
}

std::optional<gfx::Size> ControlLook::slider_thumb_size(
    const text::TextSystem& /* text*/,
    layout::Orientation /* orientation*/) const {
  return std::nullopt;
}

gfx::Size ControlLook::switch_size(const text::TextSystem& text) const {
  const text::FontHeight height = text.height(text::FontRole::plain);
  const float side = std::ceil(height.ascent + height.descent) + 2;
  return {2 * side, side};
}

void ControlLook::draw_switch(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base,
                              ControlStateFlags flags) const {
  // A slider's bar across the switch's middle, filled in the palette's
  // mark color when on, with the thumb at the end it is switched to.
  if (!(rect.x1 > rect.x0) || !(rect.y1 > rect.y0)) {
    return;
  }
  const bool on = flags.has(ControlState::activated);
  const float height = rect.y1 - rect.y0;
  const float thickness = std::max(1.0F, std::round(height / 3));
  const float middle = (rect.y0 + rect.y1) / 2;
  const gfx::Rect bar{rect.x0 + (height / 2), middle - (thickness / 2),
                      rect.x1 - (height / 2), middle + (thickness / 2)};
  const gfx::Color track = slider_bar_color(context.palette, base);
  const gfx::Color fill =
      on ? context.palette.get(ColorRole::control_mark) : track;
  draw_slider_bar(context, bar, base, fill, track, on ? 1.0F : 0.0F, flags,
                  layout::Orientation::horizontal);
  gfx::Rect thumb = on ? gfx::Rect{rect.x1 - height, rect.y0, rect.x1, rect.y1}
                       : gfx::Rect{rect.x0, rect.y0, rect.x0 + height, rect.y1};
  draw_slider_thumb(context, thumb, base, flags,
                    layout::Orientation::horizontal);
}

bool ControlLook::scroll_bars_overlay() const { return false; }

void ControlLook::draw_overlay_scroll_bar(DrawContext& context,
                                          gfx::Rect /* bar*/, gfx::Rect thumb,
                                          const gfx::Color& base,
                                          ControlStateFlags flags,
                                          layout::Orientation orientation,
                                          float opacity) const {
  // without a style of its own the thumb as it is, while shown at all
  if (opacity > 0) {
    draw_scroll_bar_thumb(context, thumb, base, flags, orientation,
                          KnobStyle::none);
  }
}

float ControlLook::menu_corner_radius() const { return 0; }

Insets ControlLook::menu_shadow_insets() const {
  return {.left = 0, .top = 0, .right = 0, .bottom = 0};
}

void ControlLook::draw_menu_shadow(DrawContext& /* context*/,
                                   gfx::Rect /* menu*/) const {}

bool ControlLook::list_rows_by_look() const { return false; }

void ControlLook::draw_list_row(DrawContext& context, gfx::Rect row,
                                const gfx::Color& /* base*/,
                                ControlStateFlags flags,
                                ListKind /* kind*/) const {
  if (flags.has(ControlState::activated)) {
    context.canvas.fill_rect(
        row,
        {.color = context.palette.get(ColorRole::list_selected_background)});
  }
}

bool ControlLook::has_stepper() const { return false; }

void ControlLook::draw_stepper_button(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags flags,
                                      ArrowDirection direction) const {
  const BorderFlags borders =
      direction == ArrowDirection::up
          ? BorderFlags(Border::left) | Border::top | Border::right
          : BorderFlags(Border::left) | Border::bottom | Border::right;
  draw_button_background(context, rect, base, flags, borders);
  draw_arrow_shape(context, rect, base, direction, flags);
}

float ControlLook::list_row_height(float height) const { return height; }

float ControlLook::list_row_text_inset(const text::TextSystem& text,
                                       ListKind /* kind*/) const {
  return default_label_spacing(text);
}

float ControlLook::column_title_height(float height) const { return height; }

void ControlLook::draw_column_title_background(DrawContext& context,
                                               gfx::Rect rect,
                                               const gfx::Color& base,
                                               ControlStateFlags flags) const {
  draw_button_background(context, rect, base, flags);
}

void ControlLook::draw_column_title_separator(
    DrawContext& context, gfx::Rect rect, const gfx::Color& line,
    const gfx::Color& light, layout::Orientation orientation) const {
  gfx::Canvas& canvas = context.canvas;
  if (orientation == layout::Orientation::horizontal) {
    canvas.fill_rect({rect.x0, rect.y1 - 1, rect.x1, rect.y1}, {.color = line});
    return;
  }

  // Haiku's: a dark line on the title's last column of pixels, a light one
  // right of it, both above the line below the titles
  canvas.fill_rect({rect.x1 - 1, rect.y0, rect.x1, rect.y1 - 1},
                   {.color = line});
  canvas.fill_rect({rect.x1, rect.y0, rect.x1 + 1, rect.y1 - 1},
                   {.color = light});
}

gfx::Rect ControlLook::sort_indicator_frame(gfx::Rect title) const {
  // Haiku's BColumnListView: 7 pixels, 4 from the right
  constexpr float size = 7.0F;
  constexpr float margin = 4.0F;
  if (title.width() <= size + (2 * margin)) {
    return {};
  }

  const float x = title.x1 - margin - size;
  const float y = std::floor(title.y0 + ((title.height() - size) / 2));
  return {x, y, x + size, y + size};
}

void ControlLook::draw_sort_indicator(DrawContext& context, gfx::Rect rect,
                                      const gfx::Color& base, bool ascending,
                                      bool primary) const {
  draw_arrow_shape(context, rect, base,
                   ascending ? ArrowDirection::up : ArrowDirection::down, {},
                   primary ? darken4_tint : darken2_tint);
}

bool ControlLook::bold_sorted_column_title() const { return false; }

Insets ControlLook::menu_item_margins(const text::TextSystem& text) const {
  // Haiku's BMenu::_InitData()
  const float label_spacing = default_label_spacing(text);
  return {.left = std::ceil(label_spacing * 2.3F),
          .top = std::ceil(label_spacing / 3.0F),
          .right = std::ceil((label_spacing / 3.0F) * 10.0F),
          .bottom = 0.0F};
}

bool ControlLook::column_row_dividers() const { return true; }

std::optional<gfx::Color> ControlLook::text_selection_background(
    const Palette& /* palette*/, ControlStateFlags /* flags*/) const {
  return std::nullopt;
}

bool ControlLook::highlights_menu_field_label() const { return true; }

std::optional<gfx::Color> ControlLook::list_background(
    const Palette& /* palette*/, ListKind /* kind*/) const {
  return std::nullopt;
}

gfx::Color ControlLook::list_item_text_color(const Palette& palette,
                                             ControlStateFlags flags,
                                             ListKind /* kind*/) const {
  return palette.get(flags.has(ControlState::activated)
                         ? ColorRole::list_selected_item_text
                         : ColorRole::list_item_text);
}

void ControlLook::draw_list_latch(DrawContext& context, gfx::Rect rect,
                                  const gfx::Color& base, bool expanded,
                                  ControlStateFlags flags,
                                  ListKind /* kind*/) const {
  // Haiku's latch (BOutlineListView::DrawLatch(), BColumnListView's): on a
  // dark background (the sum of red, green and blue as bytes at most
  // 128 * 3) lighter
  // a component that is not a number counts as 0: std::clamp() passes NaN
  // on, and its conversion to an integer is undefined
  const auto byte = [](float value) {
    const float clamped = value > 0.0F ? std::min(value, 1.0F) : 0.0F;
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): the value is not negative
    return static_cast<int>((clamped * 255.0F) + 0.5F);
  };
  const bool dark = byte(base.r) + byte(base.g) + byte(base.b) <= 128 * 3;
  float tint = dark ? lighten2_tint : darken4_tint;
  if (flags.has(ControlState::clicked)) {
    tint = dark ? lighten_max_tint : darken_max_tint;
  }
  draw_arrow_shape(context, rect, base,
                   expanded ? ArrowDirection::down : ArrowDirection::right, {},
                   tint);
}

gfx::Size ControlLook::color_well_size(const text::TextSystem& text,
                                       ColorWellStyle style) const {
  // a button's height (Haiku's: the line and 6), twice as wide
  const text::FontHeight height = text.height(text::FontRole::plain);
  const float side = std::ceil(height.ascent + height.descent) + 6;
  const float width = style == ColorWellStyle::expanded ? 3 * side : 2 * side;
  return {width, side};
}

void ControlLook::draw_color_well(DrawContext& context, gfx::Rect rect,
                                  const gfx::Color& base,
                                  const gfx::Color& color, ColorWellStyle style,
                                  ControlStateFlags flags) const {
  if (!rect.is_finite() || !(rect.x1 > rect.x0) || !(rect.y1 > rect.y0)) {
    return;
  }
  ControlStateFlags button_flags = flags;
  if (flags.has(ControlState::activated)) {
    button_flags |= ControlState::clicked;
  }
  // the color dimmed as a disabled control's
  const gfx::Color shown =
      flags.has(ControlState::disabled)
          ? gfx::Color{color.r, color.g, color.b, color.a * 0.5F}
          : color;
  // a line around the color, darker (lighter in dark mode) than it
  const auto line = [&context](gfx::Rect frame) {
    const gfx::Color edge = context.palette.is_dark()
                                ? gfx::Color{1, 1, 1, 0.3F}
                                : gfx::Color{0, 0, 0, 0.3F};
    // StrokeRect() strokes inside the frame
    context.canvas.stroke_rect(frame, {.color = edge, .stroke_width = 1});
  };

  if (style == ColorWellStyle::minimal) {
    context.canvas.fill_rect(rect, {.color = shown});
    line(rect);
    return;
  }

  gfx::Rect well = rect;
  if (style == ColorWellStyle::expanded) {
    const float side = rect.y1 - rect.y0;
    well.x1 = std::max(rect.x0, rect.x1 - side);
    gfx::Rect button{well.x1, rect.y0, rect.x1, rect.y1};
    draw_button_frame(context, button, base, base, button_flags, all_borders);
    draw_button_background(context, button, base, button_flags, all_borders);
    draw_arrow_shape(context, button, base, ArrowDirection::down, flags);
  }
  gfx::Rect frame = well;
  draw_button_frame(context, frame, base, base, button_flags, all_borders);
  draw_button_background(context, frame, base, button_flags, all_borders);
  // the color inside the button, 2 in from its background
  const gfx::Rect inner{frame.x0 + 2, frame.y0 + 2, frame.x1 - 2, frame.y1 - 2};
  if (inner.x1 > inner.x0 && inner.y1 > inner.y0) {
    context.canvas.fill_rect(inner, {.color = shown});
    line(inner);
  }
}

std::optional<gfx::Color> ControlLook::material_tint(
    Material /* material*/, const Palette& /* palette*/) const {
  return std::nullopt;
}

Insets ControlLook::mark_focus_insets(const text::TextSystem& /* text*/) const {
  return {.left = 0, .top = 0, .right = 0, .bottom = 0};
}

OutlineRowLayout ControlLook::outline_row(const text::TextSystem& text,
                                          gfx::Rect row, std::int32_t level,
                                          ListKind /* kind*/) const {
  // Haiku's BOutlineListView::LatchRect() and DrawItem()
  const float latch_width = text.font_size(text::FontRole::plain);
  const float latch_height = text.font_size(text::FontRole::plain);
  const float indent_offset =
      static_cast<float>(level) * default_item_spacing(text);
  // Haiku's inclusive height
  const float height_offset = ((row.height() - 1) / 2) - (latch_height / 2);

  const float left = row.x0 + indent_offset;
  const float top = row.y0 + height_offset;
  // Haiku's BRect(0, 0, latch_width, latch_height) covers one pixel more;
  // the item begins at its inclusive right edge
  const gfx::Rect latch = {left, top, left + latch_width + 1,
                           top + latch_height + 1};
  return {.latch = latch, .content_left = latch.x1 - 1};
}

void ControlLook::draw_menu_item_mark(DrawContext& context,
                                      const gfx::Rect& margin,
                                      const gfx::Color& color,
                                      ControlStateFlags /* flags*/) const {
  // Haiku's BMenuItem::_DrawMarkSymbol(), in its inclusive coordinates:
  // a square in the margin's middle, without a quarter on the right and a
  // twelfth on the left
  const float left_margin = margin.width();
  const float gap = left_margin / 4;
  const float left = margin.x0 + (gap / 3);
  const float right = margin.x0 + left_margin - gap;
  const float top = margin.y0;
  const float bottom = margin.y1 - 1;
  gfx::Point center{std::floor((left + right) / 2.0F),
                    std::floor((top + bottom) / 2.0F)};
  float size = std::min(bottom - top - 2, right - left);
  center.x += 0.5F;
  center.y += 0.5F;
  size *= 0.3F;

  // Haiku's BShape, stroked with a pen of 2
  const std::array<gfx::Point, 3> arrow = {
      gfx::Point{center.x - size, center.y - (size * 0.25F)},
      gfx::Point{center.x - (size * 0.25F), center.y + size},
      gfx::Point{center.x + size, center.y - size}};
  context.canvas.stroke_polyline(
      arrow, false, gfx::Paint{.color = color, .stroke_width = 2.0F});
}

void ControlLook::draw_menu_bar_item_background(DrawContext& context,
                                                gfx::Rect& rect,
                                                const gfx::Color& base,
                                                ControlStateFlags flags) const {
  draw_menu_item_background(context, rect, base, flags);
}

gfx::Color ControlLook::menu_bar_item_text_color(const Palette& palette) const {
  return palette.get(ColorRole::menu_selected_item_text);
}

std::optional<gfx::Color> ControlLook::tab_background(
    const Palette& palette) const {
  return group_background(palette);
}

std::optional<Insets> ControlLook::group_label_insets(
    const text::TextSystem& /* text*/) const {
  return std::nullopt;
}

std::optional<Insets> ControlLook::spinner_button_insets(
    const text::TextSystem& /* text*/) const {
  return std::nullopt;
}

void ControlLook::draw_spinner_button(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags flags,
                                      BorderFlags borders) const {
  draw_button_background(context, rect, base, flags, borders);
}

std::optional<gfx::Color> ControlLook::text_control_background(
    const Palette& /* palette*/, const gfx::Color& /* panel*/,
    ControlStateFlags /* flags*/) const {
  return std::nullopt;
}

text::FontRole ControlLook::button_font_role() const {
  return text::FontRole::plain;
}

text::FontRole ControlLook::group_label_font_role() const {
  return text::FontRole::bold;
}

text::FontRole ControlLook::column_title_font_role() const {
  return text::FontRole::plain;
}

gfx::Color ControlLook::column_title_text_color(const Palette& palette) const {
  return palette.get(ColorRole::panel_text);
}

Insets ControlLook::button_focus_insets(const text::TextSystem& /* text*/,
                                        ControlStateFlags /* flags*/) const {
  return {.left = 0, .top = 0, .right = 0, .bottom = 0};
}

void ControlLook::draw_button_focus_ring(DrawContext& /* context*/,
                                         const gfx::Rect& /* rect*/,
                                         const gfx::Color& /* base*/,
                                         ControlStateFlags /* flags*/) const {}

}  // namespace ngui::look
