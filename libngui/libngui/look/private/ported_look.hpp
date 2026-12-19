/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The adapter of a ported look (specification 18.3, L7): every method makes
// a CompatView over the DrawContext and calls the port of a Haiku control
// look (BeControlLook, HaikuControlLook) with Haiku's types. Rectangles go
// in as inclusive BRect and come back half-open (L6), flags as Haiku's
// bits, colors as rgb_color. The ported looks share Haiku's BControlLook
// interface, so one template serves them all.

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/control_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/decorator.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::look::details {

using compat::CompatView;
using compat::Rect;
using compat::RgbColor;

// Everything is drawn: a View records its whole DisplayList (18.3).
inline const Rect update_all(std::numeric_limits<float>::lowest(),
                             std::numeric_limits<float>::lowest(),
                             std::numeric_limits<float>::max(),
                             std::numeric_limits<float>::max());

inline Rect to_brect(const gfx::Rect& rect) {
  return {rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1};
}

inline RgbColor to_rgb(const gfx::Color& color) {
  return compat::to_rgb_color(color);
}

// For the methods of the ported look that use no font: a text system
// without metrics. They use no palette either; they get the default one.
inline const text::TextSystem& no_text() { return compat::Font().text(); }

// A label as Haiku's look expects it: NULL for none.
struct Label {
  explicit Label(std::string_view label) : text(label) {}

  [[nodiscard]] const char* get() const {
    return text.empty() ? nullptr : text.c_str();
  }

  std::string text;
};

struct TextColor {
  explicit TextColor(const gfx::Color* color) {
    if (color != nullptr) {
      value = to_rgb(*color);
    }
  }

  [[nodiscard]] const RgbColor* get() const {
    return value.has_value() ? &*value : nullptr;
  }

  std::optional<RgbColor> value;
};

// The ported look and a CompatView over \a context, for one call.
template <typename Look>
struct Port {
  explicit Port(DrawContext& context)
      : look(context.text, context.palette), view(context) {}

  Look look;
  CompatView view;
};

// Calls \a draw with the ported look, its view and \a rect as BRect, and
// writes the rectangle back half-open (L6).
template <typename Look, typename Draw>
void with_rect(DrawContext& context, gfx::Rect& rect, Draw draw) {
  Rect haiku_rect = to_brect(rect);
  {
    Port<Look> port(context);
    draw(port.look, &port.view, haiku_rect);
  }
  rect = compat::from_rect(haiku_rect);
}

template <typename Look>
class PortedLook final : public ControlLook {
 public:
  explicit PortedLook(LookInfo info) : info_(info) {}

  [[nodiscard]] LookInfo info() const override { return info_; }

  [[nodiscard]] layout::Alignment default_label_alignment() const override {
    return Look(no_text(), Palette::light()).default_label_alignment();
  }

  [[nodiscard]] float default_label_spacing(
      const text::TextSystem& text) const override {
    return Look(text, Palette::light()).default_label_spacing();
  }

  [[nodiscard]] float default_item_spacing(
      const text::TextSystem& text) const override {
    return Look(text, Palette::light()).default_item_spacing();
  }

  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_frame(view, r, update_all, to_rgb(base),
                             to_rgb(background), flags, borders);
    });
  }

  void draw_button_frame(DrawContext& context, gfx::Rect& rect, float radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_frame(view, r, update_all, radius, to_rgb(base),
                             to_rgb(background), flags, borders);
    });
  }

  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         float left_top_radius, float right_top_radius,
                         float left_bottom_radius, float right_bottom_radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_frame(view, r, update_all, left_top_radius,
                             right_top_radius, left_bottom_radius,
                             right_bottom_radius, to_rgb(base),
                             to_rgb(background), flags, borders);
    });
  }

  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, ControlStateFlags flags,
                              BorderFlags borders,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_background(view, r, update_all, to_rgb(base), flags,
                                  borders, orientation);
    });
  }

  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              float radius, const gfx::Color& base,
                              ControlStateFlags flags, BorderFlags borders,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_background(view, r, update_all, radius, to_rgb(base),
                                  flags, borders, orientation);
    });
  }

  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              float left_top_radius, float right_top_radius,
                              float left_bottom_radius,
                              float right_bottom_radius, const gfx::Color& base,
                              ControlStateFlags flags, BorderFlags borders,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_background(view, r, update_all, left_top_radius,
                                  right_top_radius, left_bottom_radius,
                                  right_bottom_radius, to_rgb(base), flags,
                                  borders, orientation);
    });
  }

  void draw_menu_bar_background(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base, ControlStateFlags flags,
                                BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_bar_background(view, r, update_all, to_rgb(base), flags,
                                    borders);
    });
  }

  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_frame(view, r, update_all, to_rgb(base),
                                 to_rgb(background), flags, borders);
    });
  }

  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_frame(view, r, update_all, radius, to_rgb(base),
                                 to_rgb(background), flags, borders);
    });
  }

  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float left_top_radius, float right_top_radius,
                             float left_bottom_radius,
                             float right_bottom_radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_frame(view, r, update_all, left_top_radius,
                                 right_top_radius, left_bottom_radius,
                                 right_bottom_radius, to_rgb(base),
                                 to_rgb(background), flags, borders);
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_background(view, r, update_all, to_rgb(base),
                                      popup_indicator, flags);
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float radius, const gfx::Color& base,
                                  bool popup_indicator,
                                  ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_background(view, r, update_all, radius, to_rgb(base),
                                      popup_indicator, flags);
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float left_top_radius, float right_top_radius,
                                  float left_bottom_radius,
                                  float right_bottom_radius,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_background(view, r, update_all, left_top_radius,
                                      right_top_radius, left_bottom_radius,
                                      right_bottom_radius, to_rgb(base),
                                      popup_indicator, flags);
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags,
                                  BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_field_background(view, r, update_all, to_rgb(base), flags,
                                      borders);
    });
  }

  void draw_menu_background(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_background(view, r, update_all, to_rgb(base), flags,
                                borders);
    });
  }

  void draw_menu_item_background(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags,
                                 BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_menu_item_background(view, r, update_all, to_rgb(base), flags,
                                     borders);
    });
  }

  void draw_status_bar(DrawContext& context, gfx::Rect& rect,
                       const gfx::Color& base, const gfx::Color& bar_color,
                       float progress_position) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_status_bar(view, r, update_all, to_rgb(base), to_rgb(bar_color),
                           progress_position);
    });
  }

  void draw_check_box(DrawContext& context, gfx::Rect& rect,
                      const gfx::Color& base,
                      ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_check_box(view, r, update_all, to_rgb(base), flags);
    });
  }

  void draw_radio_button(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base,
                         ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_radio_button(view, r, update_all, to_rgb(base), flags);
    });
  }

  void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect1, gfx::Rect& rect2,
      const gfx::Color& base, ControlStateFlags flags,
      layout::Orientation orientation) const override {
    Rect haiku_rect1 = to_brect(rect1);
    Rect haiku_rect2 = to_brect(rect2);
    {
      Port<Look> port(context);
      port.look.draw_scroll_bar_background(&port.view, haiku_rect1, haiku_rect2,
                                           update_all, to_rgb(base), flags,
                                           orientation);
    }
    rect1 = compat::from_rect(haiku_rect1);
    rect2 = compat::from_rect(haiku_rect2);
  }

  void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_scroll_bar_background(view, r, update_all, to_rgb(base), flags,
                                      orientation);
    });
  }

  void draw_scroll_view_frame(DrawContext& context, gfx::Rect& rect,
                              gfx::Rect vertical_scroll_bar_frame,
                              gfx::Rect horizontal_scroll_bar_frame,
                              const gfx::Color& base, BorderStyle border_style,
                              ControlStateFlags flags,
                              BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_scroll_view_frame(view, r, update_all,
                                  to_brect(vertical_scroll_bar_frame),
                                  to_brect(horizontal_scroll_bar_frame),
                                  to_rgb(base), border_style, flags, borders);
    });
  }

  void draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                        const gfx::Color& base, ArrowDirection direction,
                        ControlStateFlags flags, float tint) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_arrow_shape(view, r, update_all, to_rgb(base), direction, flags,
                            tint);
    });
  }

  [[nodiscard]] gfx::Color slider_bar_color(
      const Palette& palette, const gfx::Color& base) const override {
    return compat::to_color(
        Look(no_text(), palette).slider_bar_color(to_rgb(base)));
  }

  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color left_fill_color,
                       gfx::Color right_fill_color, float slider_scale,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override {
    Port<Look> port(context);
    port.look.draw_slider_bar(&port.view, to_brect(rect), update_all,
                              to_rgb(base), to_rgb(left_fill_color),
                              to_rgb(right_fill_color), slider_scale, flags,
                              orientation);
  }

  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color fill_color,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override {
    Port<Look> port(context);
    port.look.draw_slider_bar(&port.view, to_brect(rect), update_all,
                              to_rgb(base), to_rgb(fill_color), flags,
                              orientation);
  }

  void draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_slider_thumb(view, r, update_all, to_rgb(base), flags,
                             orientation);
    });
  }

  void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_slider_triangle(view, r, update_all, to_rgb(base), flags,
                                orientation);
    });
  }

  void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, const gfx::Color& fill,
                            ControlStateFlags flags,
                            layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_slider_triangle(view, r, update_all, to_rgb(base), to_rgb(fill),
                                flags, orientation);
    });
  }

  void draw_slider_hash_marks(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, std::int32_t count,
                              HashMarkLocation location,
                              ControlStateFlags flags,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_slider_hash_marks(view, r, update_all, to_rgb(base), count,
                                  location, flags, orientation);
    });
  }

  void draw_active_tab(DrawContext& context, gfx::Rect& rect,
                       const gfx::Color& base, ControlStateFlags flags,
                       BorderFlags borders, Border side, std::int32_t index,
                       std::int32_t selected, std::int32_t first,
                       std::int32_t last) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_active_tab(view, r, update_all, to_rgb(base), flags, borders,
                           side, index, selected, first, last);
    });
  }

  void draw_inactive_tab(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         BorderFlags borders, Border side, std::int32_t index,
                         std::int32_t selected, std::int32_t first,
                         std::int32_t last) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_inactive_tab(view, r, update_all, to_rgb(base), flags, borders,
                             side, index, selected, first, last);
    });
  }

  void draw_splitter(DrawContext& context, gfx::Rect& rect,
                     const gfx::Color& base, layout::Orientation orientation,
                     ControlStateFlags flags,
                     BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_splitter(view, r, update_all, to_rgb(base), orientation, flags,
                         borders);
    });
  }

  void draw_border(DrawContext& context, gfx::Rect& rect,
                   const gfx::Color& base, BorderStyle border_style,
                   ControlStateFlags flags,
                   BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_border(view, r, update_all, to_rgb(base), border_style, flags,
                       borders);
    });
  }

  void draw_raised_border(DrawContext& context, gfx::Rect& rect,
                          const gfx::Color& base, ControlStateFlags flags,
                          BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_raised_border(view, r, update_all, to_rgb(base), flags,
                              borders);
    });
  }

  void draw_group_frame(DrawContext& context, gfx::Rect& rect,
                        const gfx::Color& base,
                        BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_group_frame(view, r, update_all, to_rgb(base), borders);
    });
  }

  void draw_text_control_border(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base, ControlStateFlags flags,
                                BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_text_control_border(view, r, update_all, to_rgb(base), flags,
                                    borders);
    });
  }

  void draw_label(DrawContext& context, std::string_view label, gfx::Rect rect,
                  const gfx::Color& base, ControlStateFlags flags,
                  const gfx::Color* text_color) const override {
    draw_label(context, label, rect, base, flags, default_label_alignment(),
               text_color);
  }

  void draw_label(DrawContext& context, std::string_view label, gfx::Rect rect,
                  const gfx::Color& base, ControlStateFlags flags,
                  const layout::Alignment& alignment,
                  const gfx::Color* text_color) const override {
    const Label text(label);
    const TextColor color(text_color);
    Port<Look> port(context);
    port.look.draw_label(&port.view, text.get(), to_brect(rect), update_all,
                         to_rgb(base), flags, alignment, color.get());
  }

  void draw_label(DrawContext& context, std::string_view label,
                  const gfx::Color& base, ControlStateFlags flags,
                  const gfx::Point& where,
                  const gfx::Color* text_color) const override {
    const Label text(label);
    const TextColor color(text_color);
    Port<Look> port(context);
    port.look.draw_label(&port.view, text.get(), to_rgb(base), flags,
                         compat::Point(where.x, where.y), color.get());
  }

  using ControlLook::draw_label;

  void draw_label(DrawContext& context, std::string_view label,
                  gfx::ImageHandle icon, gfx::Rect rect, const gfx::Color& base,
                  ControlStateFlags flags, const layout::Alignment& alignment,
                  const gfx::Color* text_color) const override {
    const Label text(label);
    const TextColor color(text_color);
    const compat::Bitmap bitmap(icon);
    Port<Look> port(context);
    port.look.draw_label(&port.view, text.get(), icon != 0 ? &bitmap : nullptr,
                         to_brect(rect), update_all, to_rgb(base), flags,
                         alignment, color.get());
  }

  [[nodiscard]] Insets frame_insets(const text::TextSystem& text,
                                    FrameType frame_type,
                                    ControlStateFlags flags) const override {
    Insets insets{};
    Look(text, Palette::light())
        .get_frame_insets(frame_type, flags, insets.left, insets.top,
                          insets.right, insets.bottom);
    return insets;
  }

  [[nodiscard]] Insets background_insets(
      const text::TextSystem& text, BackgroundType background_type,
      ControlStateFlags flags) const override {
    Insets insets{};
    Look(text, Palette::light())
        .get_background_insets(background_type, flags, insets.left, insets.top,
                               insets.right, insets.bottom);
    return insets;
  }

  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_with_pop_up_background(view, r, update_all, to_rgb(base),
                                              flags, borders, orientation);
    });
  }

  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_with_pop_up_background(view, r, update_all, radius,
                                              to_rgb(base), flags, borders,
                                              orientation);
    });
  }

  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_button_with_pop_up_background(
          view, r, update_all, left_top_radius, right_top_radius,
          left_bottom_radius, right_bottom_radius, to_rgb(base), flags, borders,
          orientation);
    });
  }

  void draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                      const gfx::Color& base, ControlStateFlags flags,
                      BorderFlags borders, BorderStyle border_style,
                      Border side) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_tab_frame(view, r, update_all, to_rgb(base), flags, borders,
                          border_style, side);
    });
  }

  void draw_scroll_bar_button(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, const gfx::Color& text,
                              ControlStateFlags flags, ArrowDirection direction,
                              layout::Orientation orientation,
                              bool down) const override {
    Port<Look> port(context);
    port.look.draw_scroll_bar_button(&port.view, to_brect(rect), update_all,
                                     to_rgb(base), to_rgb(text), flags,
                                     direction, orientation, down);
  }

  void draw_scroll_bar_thumb(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base, ControlStateFlags flags,
                             layout::Orientation orientation,
                             KnobStyle knob_style) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, Rect& r) {
      look.draw_scroll_bar_thumb(view, r, update_all, to_rgb(base), flags,
                                 orientation, knob_style);
    });
  }

  void draw_scroll_bar_border(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, ControlStateFlags flags,
                              layout::Orientation orientation) const override {
    Port<Look> port(context);
    port.look.draw_scroll_bar_border(&port.view, to_brect(rect), update_all,
                                     to_rgb(base), flags, orientation);
  }

  [[nodiscard]] float scroll_bar_width(
      const text::TextSystem& text,
      layout::Orientation /*orientation*/) const override {
    // Haiku's BControlLook::GetScrollBarWidth():
    // max(ComposeSpacing(B_USE_CORNER_SPACING), 14) with
    // ComposeSpacing(B_USE_CORNER_SPACING) = ceilf(default_item_spacing()
    // * 1.272f).
    const float item_spacing =
        Look(text, Palette::light()).default_item_spacing();
    return std::max(std::ceil(item_spacing * 1.272F), 14.0F);
  }

  // Haiku's decorator of this look (BeDecorator, DefaultDecorator,
  // FlatDecorator), ported with it (ADR-053)
  [[nodiscard]] std::unique_ptr<WindowDecorator> create_window_decorator(
      const text::TextSystem& text) const override {
    return make_decorator(info_.id, text);
  }

 private:
  LookInfo info_;
};

}  // namespace ngui::look::details
