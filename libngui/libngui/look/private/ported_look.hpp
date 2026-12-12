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

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>

#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/control_look.hpp>
#include <libngui/look/private/decorator.hpp>

namespace ngui::look::details {

using compat::BRect;
using compat::CompatView;
using compat::rgb_color;

// Everything is drawn: a View records its whole DisplayList (18.3).
inline const BRect update_all(std::numeric_limits<float>::lowest(),
                              std::numeric_limits<float>::lowest(),
                              std::numeric_limits<float>::max(),
                              std::numeric_limits<float>::max());

inline BRect to_brect(const gfx::Rect& rect) {
  return {rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1};
}

inline rgb_color to_rgb(const gfx::Color& color) {
  return compat::ToRgbColor(color);
}

inline std::uint32_t to_haiku(ControlStateFlags flags) {
  struct Bit {
    ControlState state;
    std::uint32_t haiku;
  };
  static constexpr auto bits = std::to_array<Bit>(
      {{.state = ControlState::focused,
        .haiku = compat::BControlLook::B_FOCUSED},
       {.state = ControlState::clicked,
        .haiku = compat::BControlLook::B_CLICKED},
       {.state = ControlState::activated,
        .haiku = compat::BControlLook::B_ACTIVATED},
       {.state = ControlState::hover, .haiku = compat::BControlLook::B_HOVER},
       {.state = ControlState::disabled,
        .haiku = compat::BControlLook::B_DISABLED},
       {.state = ControlState::default_button,
        .haiku = compat::BControlLook::B_DEFAULT_BUTTON},
       {.state = ControlState::ignore_outline,
        .haiku = compat::BControlLook::B_IGNORE_OUTLINE},
       {.state = ControlState::partially_activated,
        .haiku = compat::BControlLook::B_PARTIALLY_ACTIVATED},
       {.state = ControlState::flat, .haiku = compat::BControlLook::B_FLAT},
       {.state = ControlState::invalid,
        .haiku = compat::BControlLook::B_INVALID},
       {.state = ControlState::is_control,
        .haiku = compat::BControlLook::B_IS_CONTROL},
       {.state = ControlState::label_halo,
        .haiku = compat::BControlLook::B_LABEL_HALO},
       {.state = ControlState::blend_frame,
        .haiku = compat::BControlLook::B_BLEND_FRAME}});
  std::uint32_t haiku = 0;
  for (const Bit& bit : bits) {
    if (flags.has(bit.state)) {
      haiku |= bit.haiku;
    }
  }
  return haiku;
}

inline std::uint32_t to_haiku(BorderFlags borders) {
  std::uint32_t haiku = 0;
  if (borders.has(Border::left)) {
    haiku |= compat::BControlLook::B_LEFT_BORDER;
  }
  if (borders.has(Border::right)) {
    haiku |= compat::BControlLook::B_RIGHT_BORDER;
  }
  if (borders.has(Border::top)) {
    haiku |= compat::BControlLook::B_TOP_BORDER;
  }
  if (borders.has(Border::bottom)) {
    haiku |= compat::BControlLook::B_BOTTOM_BORDER;
  }
  return haiku;
}

// A tab side is one border (BTabView::tab_side has the same bits).
inline std::uint32_t to_haiku(Border side) {
  return to_haiku(BorderFlags(side));
}

inline std::uint32_t to_haiku(ArrowDirection direction) {
  switch (direction) {
    case ArrowDirection::left:
      return compat::BControlLook::B_LEFT_ARROW;
    case ArrowDirection::right:
      return compat::BControlLook::B_RIGHT_ARROW;
    case ArrowDirection::up:
      return compat::BControlLook::B_UP_ARROW;
    case ArrowDirection::down:
      return compat::BControlLook::B_DOWN_ARROW;
    case ArrowDirection::left_up:
      return compat::BControlLook::B_LEFT_UP_ARROW;
    case ArrowDirection::right_up:
      return compat::BControlLook::B_RIGHT_UP_ARROW;
    case ArrowDirection::right_down:
      return compat::BControlLook::B_RIGHT_DOWN_ARROW;
    case ArrowDirection::left_down:
      return compat::BControlLook::B_LEFT_DOWN_ARROW;
  }
  return compat::BControlLook::B_LEFT_ARROW;
}

inline std::uint32_t to_haiku(KnobStyle knob_style) {
  switch (knob_style) {
    case KnobStyle::none:
      return compat::BControlLook::B_KNOB_NONE;
    case KnobStyle::dots:
      return compat::BControlLook::B_KNOB_DOTS;
    case KnobStyle::lines:
      return compat::BControlLook::B_KNOB_LINES;
  }
  return compat::BControlLook::B_KNOB_NONE;
}

inline compat::hash_mark_location to_haiku(HashMarkLocation location) {
  switch (location) {
    case HashMarkLocation::none:
      return compat::B_HASH_MARKS_NONE;
    case HashMarkLocation::top_or_left:
      return compat::B_HASH_MARKS_TOP;
    case HashMarkLocation::bottom_or_right:
      return compat::B_HASH_MARKS_BOTTOM;
    case HashMarkLocation::both:
      return compat::B_HASH_MARKS_BOTH;
  }
  return compat::B_HASH_MARKS_NONE;
}

inline compat::BControlLook::frame_type to_haiku(FrameType frame_type) {
  switch (frame_type) {
    case FrameType::button:
      return compat::BControlLook::B_BUTTON_FRAME;
    case FrameType::group:
      return compat::BControlLook::B_GROUP_FRAME;
    case FrameType::menu_field:
      return compat::BControlLook::B_MENU_FIELD_FRAME;
    case FrameType::scroll_view:
      return compat::BControlLook::B_SCROLL_VIEW_FRAME;
    case FrameType::text_control:
      return compat::BControlLook::B_TEXT_CONTROL_FRAME;
  }
  return compat::BControlLook::B_BUTTON_FRAME;
}

inline compat::BControlLook::background_type to_haiku(
    BackgroundType background_type) {
  switch (background_type) {
    case BackgroundType::button:
      return compat::BControlLook::B_BUTTON_BACKGROUND;
    case BackgroundType::button_with_pop_up:
      return compat::BControlLook::B_BUTTON_WITH_POP_UP_BACKGROUND;
    case BackgroundType::menu:
      return compat::BControlLook::B_MENU_BACKGROUND;
    case BackgroundType::menu_bar:
      return compat::BControlLook::B_MENU_BAR_BACKGROUND;
    case BackgroundType::menu_field:
      return compat::BControlLook::B_MENU_FIELD_BACKGROUND;
    case BackgroundType::menu_item:
      return compat::BControlLook::B_MENU_ITEM_BACKGROUND;
    case BackgroundType::horizontal_scroll_bar:
      return compat::BControlLook::B_HORIZONTAL_SCROLL_BAR_BACKGROUND;
    case BackgroundType::vertical_scroll_bar:
      return compat::BControlLook::B_VERTICAL_SCROLL_BAR_BACKGROUND;
  }
  return compat::BControlLook::B_BUTTON_BACKGROUND;
}

// For the methods of the ported look that use no font: a text system
// without metrics. They use no palette either; they get the default one.
inline const text::TextSystem& no_text() { return compat::BFont().Text(); }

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

  [[nodiscard]] const rgb_color* get() const {
    return value.has_value() ? &*value : nullptr;
  }

  std::optional<rgb_color> value;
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
  BRect haiku_rect = to_brect(rect);
  {
    Port<Look> port(context);
    draw(port.look, &port.view, haiku_rect);
  }
  rect = compat::FromBRect(haiku_rect);
}

template <typename Look>
class PortedLook final : public ControlLook {
 public:
  explicit PortedLook(LookInfo info) : info_(info) {}

  [[nodiscard]] LookInfo info() const override { return info_; }

  [[nodiscard]] layout::Alignment default_label_alignment() const override {
    return Look(no_text(), Palette::get_default()).DefaultLabelAlignment();
  }

  [[nodiscard]] float default_label_spacing(
      const text::TextSystem& text) const override {
    return Look(text, Palette::get_default()).DefaultLabelSpacing();
  }

  [[nodiscard]] float default_item_spacing(
      const text::TextSystem& text) const override {
    return Look(text, Palette::get_default()).DefaultItemSpacing();
  }

  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonFrame(view, r, update_all, to_rgb(base),
                           to_rgb(background), to_haiku(flags),
                           to_haiku(borders));
    });
  }

  void draw_button_frame(DrawContext& context, gfx::Rect& rect, float radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonFrame(view, r, update_all, radius, to_rgb(base),
                           to_rgb(background), to_haiku(flags),
                           to_haiku(borders));
    });
  }

  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         float left_top_radius, float right_top_radius,
                         float left_bottom_radius, float right_bottom_radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonFrame(
          view, r, update_all, left_top_radius, right_top_radius,
          left_bottom_radius, right_bottom_radius, to_rgb(base),
          to_rgb(background), to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, ControlStateFlags flags,
                              BorderFlags borders,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonBackground(view, r, update_all, to_rgb(base),
                                to_haiku(flags), to_haiku(borders),
                                orientation);
    });
  }

  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              float radius, const gfx::Color& base,
                              ControlStateFlags flags, BorderFlags borders,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonBackground(view, r, update_all, radius, to_rgb(base),
                                to_haiku(flags), to_haiku(borders),
                                orientation);
    });
  }

  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              float left_top_radius, float right_top_radius,
                              float left_bottom_radius,
                              float right_bottom_radius, const gfx::Color& base,
                              ControlStateFlags flags, BorderFlags borders,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonBackground(
          view, r, update_all, left_top_radius, right_top_radius,
          left_bottom_radius, right_bottom_radius, to_rgb(base),
          to_haiku(flags), to_haiku(borders), orientation);
    });
  }

  void draw_menu_bar_background(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base, ControlStateFlags flags,
                                BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuBarBackground(view, r, update_all, to_rgb(base),
                                 to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldFrame(view, r, update_all, to_rgb(base),
                              to_rgb(background), to_haiku(flags),
                              to_haiku(borders));
    });
  }

  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldFrame(view, r, update_all, radius, to_rgb(base),
                              to_rgb(background), to_haiku(flags),
                              to_haiku(borders));
    });
  }

  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float left_top_radius, float right_top_radius,
                             float left_bottom_radius,
                             float right_bottom_radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldFrame(
          view, r, update_all, left_top_radius, right_top_radius,
          left_bottom_radius, right_bottom_radius, to_rgb(base),
          to_rgb(background), to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldBackground(view, r, update_all, to_rgb(base),
                                   popup_indicator, to_haiku(flags));
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float radius, const gfx::Color& base,
                                  bool popup_indicator,
                                  ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldBackground(view, r, update_all, radius, to_rgb(base),
                                   popup_indicator, to_haiku(flags));
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float left_top_radius, float right_top_radius,
                                  float left_bottom_radius,
                                  float right_bottom_radius,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldBackground(view, r, update_all, left_top_radius,
                                   right_top_radius, left_bottom_radius,
                                   right_bottom_radius, to_rgb(base),
                                   popup_indicator, to_haiku(flags));
    });
  }

  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags,
                                  BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuFieldBackground(view, r, update_all, to_rgb(base),
                                   to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_menu_background(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuBackground(view, r, update_all, to_rgb(base),
                              to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_menu_item_background(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags,
                                 BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawMenuItemBackground(view, r, update_all, to_rgb(base),
                                  to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_status_bar(DrawContext& context, gfx::Rect& rect,
                       const gfx::Color& base, const gfx::Color& bar_color,
                       float progress_position) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawStatusBar(view, r, update_all, to_rgb(base), to_rgb(bar_color),
                         progress_position);
    });
  }

  void draw_check_box(DrawContext& context, gfx::Rect& rect,
                      const gfx::Color& base,
                      ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawCheckBox(view, r, update_all, to_rgb(base), to_haiku(flags));
    });
  }

  void draw_radio_button(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base,
                         ControlStateFlags flags) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawRadioButton(view, r, update_all, to_rgb(base), to_haiku(flags));
    });
  }

  void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect1, gfx::Rect& rect2,
      const gfx::Color& base, ControlStateFlags flags,
      layout::Orientation orientation) const override {
    BRect haiku_rect1 = to_brect(rect1);
    BRect haiku_rect2 = to_brect(rect2);
    {
      Port<Look> port(context);
      port.look.DrawScrollBarBackground(&port.view, haiku_rect1, haiku_rect2,
                                        update_all, to_rgb(base),
                                        to_haiku(flags), orientation);
    }
    rect1 = compat::FromBRect(haiku_rect1);
    rect2 = compat::FromBRect(haiku_rect2);
  }

  void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawScrollBarBackground(view, r, update_all, to_rgb(base),
                                   to_haiku(flags), orientation);
    });
  }

  void draw_scroll_view_frame(DrawContext& context, gfx::Rect& rect,
                              gfx::Rect vertical_scroll_bar_frame,
                              gfx::Rect horizontal_scroll_bar_frame,
                              const gfx::Color& base, BorderStyle border_style,
                              ControlStateFlags flags,
                              BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawScrollViewFrame(
          view, r, update_all, to_brect(vertical_scroll_bar_frame),
          to_brect(horizontal_scroll_bar_frame), to_rgb(base), border_style,
          to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                        const gfx::Color& base, ArrowDirection direction,
                        ControlStateFlags flags, float tint) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawArrowShape(view, r, update_all, to_rgb(base),
                          to_haiku(direction), to_haiku(flags), tint);
    });
  }

  [[nodiscard]] gfx::Color slider_bar_color(
      const Palette& palette, const gfx::Color& base) const override {
    return compat::ToColor(
        Look(no_text(), palette).SliderBarColor(to_rgb(base)));
  }

  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color left_fill_color,
                       gfx::Color right_fill_color, float slider_scale,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override {
    Port<Look> port(context);
    port.look.DrawSliderBar(&port.view, to_brect(rect), update_all,
                            to_rgb(base), to_rgb(left_fill_color),
                            to_rgb(right_fill_color), slider_scale,
                            to_haiku(flags), orientation);
  }

  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color fill_color,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override {
    Port<Look> port(context);
    port.look.DrawSliderBar(&port.view, to_brect(rect), update_all,
                            to_rgb(base), to_rgb(fill_color), to_haiku(flags),
                            orientation);
  }

  void draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawSliderThumb(view, r, update_all, to_rgb(base), to_haiku(flags),
                           orientation);
    });
  }

  void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawSliderTriangle(view, r, update_all, to_rgb(base),
                              to_haiku(flags), orientation);
    });
  }

  void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, const gfx::Color& fill,
                            ControlStateFlags flags,
                            layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawSliderTriangle(view, r, update_all, to_rgb(base), to_rgb(fill),
                              to_haiku(flags), orientation);
    });
  }

  void draw_slider_hash_marks(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, std::int32_t count,
                              HashMarkLocation location,
                              ControlStateFlags flags,
                              layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawSliderHashMarks(view, r, update_all, to_rgb(base), count,
                               to_haiku(location), to_haiku(flags),
                               orientation);
    });
  }

  void draw_active_tab(DrawContext& context, gfx::Rect& rect,
                       const gfx::Color& base, ControlStateFlags flags,
                       BorderFlags borders, Border side, std::int32_t index,
                       std::int32_t selected, std::int32_t first,
                       std::int32_t last) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawActiveTab(view, r, update_all, to_rgb(base), to_haiku(flags),
                         to_haiku(borders), to_haiku(side), index, selected,
                         first, last);
    });
  }

  void draw_inactive_tab(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         BorderFlags borders, Border side, std::int32_t index,
                         std::int32_t selected, std::int32_t first,
                         std::int32_t last) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawInactiveTab(view, r, update_all, to_rgb(base), to_haiku(flags),
                           to_haiku(borders), to_haiku(side), index, selected,
                           first, last);
    });
  }

  void draw_splitter(DrawContext& context, gfx::Rect& rect,
                     const gfx::Color& base, layout::Orientation orientation,
                     ControlStateFlags flags,
                     BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawSplitter(view, r, update_all, to_rgb(base), orientation,
                        to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_border(DrawContext& context, gfx::Rect& rect,
                   const gfx::Color& base, BorderStyle border_style,
                   ControlStateFlags flags,
                   BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawBorder(view, r, update_all, to_rgb(base), border_style,
                      to_haiku(flags), to_haiku(borders));
    });
  }

  void draw_raised_border(DrawContext& context, gfx::Rect& rect,
                          const gfx::Color& base, ControlStateFlags flags,
                          BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawRaisedBorder(view, r, update_all, to_rgb(base), to_haiku(flags),
                            to_haiku(borders));
    });
  }

  void draw_group_frame(DrawContext& context, gfx::Rect& rect,
                        const gfx::Color& base,
                        BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawGroupFrame(view, r, update_all, to_rgb(base), to_haiku(borders));
    });
  }

  void draw_text_control_border(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base, ControlStateFlags flags,
                                BorderFlags borders) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawTextControlBorder(view, r, update_all, to_rgb(base),
                                 to_haiku(flags), to_haiku(borders));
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
    port.look.DrawLabel(&port.view, text.get(), to_brect(rect), update_all,
                        to_rgb(base), to_haiku(flags), alignment, color.get());
  }

  void draw_label(DrawContext& context, std::string_view label,
                  const gfx::Color& base, ControlStateFlags flags,
                  const gfx::Point& where,
                  const gfx::Color* text_color) const override {
    const Label text(label);
    const TextColor color(text_color);
    Port<Look> port(context);
    port.look.DrawLabel(&port.view, text.get(), to_rgb(base), to_haiku(flags),
                        compat::BPoint(where.x, where.y), color.get());
  }

  using ControlLook::draw_label;

  void draw_label(DrawContext& context, std::string_view label,
                  gfx::ImageHandle icon, gfx::Rect rect, const gfx::Color& base,
                  ControlStateFlags flags, const layout::Alignment& alignment,
                  const gfx::Color* text_color) const override {
    const Label text(label);
    const TextColor color(text_color);
    const compat::BBitmap bitmap(icon);
    Port<Look> port(context);
    port.look.DrawLabel(&port.view, text.get(), icon != 0 ? &bitmap : nullptr,
                        to_brect(rect), update_all, to_rgb(base),
                        to_haiku(flags), alignment, color.get());
  }

  [[nodiscard]] Insets frame_insets(const text::TextSystem& text,
                                    FrameType frame_type,
                                    ControlStateFlags flags) const override {
    Insets insets{};
    Look(text, Palette::get_default())
        .GetFrameInsets(to_haiku(frame_type), to_haiku(flags), insets.left,
                        insets.top, insets.right, insets.bottom);
    return insets;
  }

  [[nodiscard]] Insets background_insets(
      const text::TextSystem& text, BackgroundType background_type,
      ControlStateFlags flags) const override {
    Insets insets{};
    Look(text, Palette::get_default())
        .GetBackgroundInsets(to_haiku(background_type), to_haiku(flags),
                             insets.left, insets.top, insets.right,
                             insets.bottom);
    return insets;
  }

  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonWithPopUpBackground(view, r, update_all, to_rgb(base),
                                         to_haiku(flags), to_haiku(borders),
                                         orientation);
    });
  }

  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonWithPopUpBackground(view, r, update_all, radius,
                                         to_rgb(base), to_haiku(flags),
                                         to_haiku(borders), orientation);
    });
  }

  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawButtonWithPopUpBackground(
          view, r, update_all, left_top_radius, right_top_radius,
          left_bottom_radius, right_bottom_radius, to_rgb(base),
          to_haiku(flags), to_haiku(borders), orientation);
    });
  }

  void draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                      const gfx::Color& base, ControlStateFlags flags,
                      BorderFlags borders, BorderStyle border_style,
                      Border side) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawTabFrame(view, r, update_all, to_rgb(base), to_haiku(flags),
                        to_haiku(borders), border_style, to_haiku(side));
    });
  }

  void draw_scroll_bar_button(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, const gfx::Color& text,
                              ControlStateFlags flags, ArrowDirection direction,
                              layout::Orientation orientation,
                              bool down) const override {
    Port<Look> port(context);
    port.look.DrawScrollBarButton(
        &port.view, to_brect(rect), update_all, to_rgb(base), to_rgb(text),
        to_haiku(flags), static_cast<std::int32_t>(to_haiku(direction)),
        orientation, down);
  }

  void draw_scroll_bar_thumb(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base, ControlStateFlags flags,
                             layout::Orientation orientation,
                             KnobStyle knob_style) const override {
    with_rect<Look>(context, rect, [&](Look& look, CompatView* view, BRect& r) {
      look.DrawScrollBarThumb(view, r, update_all, to_rgb(base),
                              to_haiku(flags), orientation,
                              to_haiku(knob_style));
    });
  }

  void draw_scroll_bar_border(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, ControlStateFlags flags,
                              layout::Orientation orientation) const override {
    Port<Look> port(context);
    port.look.DrawScrollBarBorder(&port.view, to_brect(rect), update_all,
                                  to_rgb(base), to_haiku(flags), orientation);
  }

  [[nodiscard]] float scroll_bar_width(const text::TextSystem& text,
                                       layout::Orientation) const override {
    // Haiku's BControlLook::GetScrollBarWidth():
    // max(ComposeSpacing(B_USE_CORNER_SPACING), 14) with
    // ComposeSpacing(B_USE_CORNER_SPACING) = ceilf(default_item_spacing()
    // * 1.272f).
    const float item_spacing =
        Look(text, Palette::get_default()).DefaultItemSpacing();
    return std::max(std::ceil(item_spacing * 1.272f), 14.0f);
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
