/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/ControlLook.h and
 * src/kits/interface/ControlLook.cpp (commit b1d497bb69). Internal to the
 * compatibility layer (specification 17): the constants of BControlLook and
 * ShouldDraw(), as base of the 1:1 ports. The virtual interface is the one of
 * ngui::look::ControlLook; a port's adapter converts at it.
 */
#pragma once

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

// The ported looks draw into a BView; here that is the CompatView.

class ControlLook {
 protected:
  // Haiku transforms the corners to view coordinates first; the
  // CompatView has no transformation of its own, the Canvas does that.
  static bool should_draw(CompatView* view, const Rect& rect,
                          const Rect& update_rect) {
    (void)view;
    return rect.is_valid() && rect.intersects(update_rect);
  }

  // NewGUI: how many hash marks of \a count a slider's look draws along
  // \a rect: at least the two at its ends, as Haiku, and at most one for each
  // pixel. Every mark is two lines, so a number from a computation must not
  // decide how long the window's thread draws (ADR-138); Haiku drew them all.
  static std::int32_t hash_marks_along(const Rect& rect, std::int32_t count,
                                       layout::Orientation orientation) {
    constexpr float most = 65536.0F;
    // inclusive bounds: a rectangle of width() 0 is a pixel wide
    const float pixels = std::ceil(
        (orientation == layout::Orientation::horizontal ? rect.width()
                                                        : rect.height()) +
        1);
    const auto limit = static_cast<std::int32_t>(pixels < most ? pixels : most);
    return std::max<std::int32_t>(std::min(count, limit), 2);
  }

  // NewGUI: the parts that the ports of Be's and Haiku's looks share word for
  // word, with the port that draws as \a port: they have no virtual base in
  // common (each is a 1:1 port of its own class).

  // A slider's bar with the part left of (below) \a slider_scale in
  // \a left_fill_color and the rest in \a right_fill_color: the port's
  // one-color draw_slider_bar() twice, clipped.
  template <class Look>
  static void draw_slider_bar_in_two(
      Look& port, CompatView* view, Rect rect, const Rect& update_rect,
      const RgbColor& base, RgbColor left_fill_color, RgbColor right_fill_color,
      float slider_scale, look::ControlStateFlags flags,
      layout::Orientation orientation) {
    if (!should_draw(view, rect, update_rect)) {
      return;
    }

    // separate the bar in two sides
    float slider_position = 0.0F;
    Rect left_bar_side = rect;
    Rect right_bar_side = rect;

    if (orientation == layout::Orientation::horizontal) {
      slider_position =
          std::floor(rect.left + 2 + ((rect.width() - 2) * slider_scale));
      left_bar_side.right = slider_position - 1;
      right_bar_side.left = slider_position;
    } else {
      // NOTE: position is reverse of coords
      slider_position = std::floor(static_cast<float>(
          rect.top + 2 + ((rect.height() - 2) * (1.0 - slider_scale))));
      left_bar_side.top = slider_position;
      right_bar_side.bottom = slider_position - 1;
    }

    view->push_state();
    view->clip_to_rect(left_bar_side);
    port.draw_slider_bar(view, rect, update_rect, base, left_fill_color, flags,
                         orientation);
    view->pop_state();

    view->push_state();
    view->clip_to_rect(right_bar_side);
    port.draw_slider_bar(view, rect, update_rect, base, right_fill_color, flags,
                         orientation);
    view->pop_state();
  }
  // A splitter: its frame (the port's draw_raised_border()), the
  // background and a line of dots in the middle, darker while clicked or
  // activated.
  template <class Look>
  static void draw_dotted_splitter(Look& port, CompatView* view, Rect& rect,
                                   const Rect& update_rect,
                                   const RgbColor& base,
                                   layout::Orientation orientation,
                                   look::ControlStateFlags flags,
                                   look::BorderFlags borders) {
    if (!should_draw(view, rect, update_rect)) {
      return;
    }

    RgbColor background{};
    if (flags.has_any(
            (look::ControlState::clicked | look::ControlState::activated))) {
      background = tint_color(base, look::darken1_tint);
    } else {
      background = base;
    }

    const RgbColor light = tint_color(background, 0.6F);
    const RgbColor shadow = tint_color(background, 1.21F);

    // frame
    if (!borders.is_empty() && rect.width() > 3 && rect.height() > 3) {
      port.draw_raised_border(view, rect, update_rect, background, flags,
                              borders);
    }

    // dots and rest of background
    if (orientation == layout::Orientation::horizontal) {
      if (rect.width() > 2) {
        // background on left/right
        Region region(rect);
        rect.left = std::floor(
            static_cast<float>(((rect.left + rect.right) / 2.0) - 0.5));
        rect.right = rect.left + 1;
        region.exclude(rect);
        view->set_high_color(background);
        view->fill_region(&region);
      }

      Point dot = rect.left_top();
      const Point stop = rect.left_bottom();
      std::int32_t num = 1;
      // NewGUI: from 2^24 on a float has no next whole number; adding 1 leaves
      // the position where it is, and the dots end there
      float drawn = -std::numeric_limits<float>::infinity();
      while (dot.y <= stop.y && dot.y > drawn) {
        RgbColor col1{};
        RgbColor col2{};
        switch (num) {
          case 1:
            col1 = background;
            col2 = background;
            break;
          case 2:
            col1 = shadow;
            col2 = background;
            break;
          case 3:
          default:
            col1 = background;
            col2 = light;
            num = 0;
            break;
        }
        view->set_high_color(col1);
        view->stroke_line(dot, dot, Pattern::solid_high);
        view->set_high_color(col2);
        dot.x++;
        view->stroke_line(dot, dot, Pattern::solid_high);
        dot.x -= 1.0F;
        // next pixel
        num++;
        drawn = dot.y;
        dot.y++;
      }
    } else {
      if (rect.height() > 2) {
        // background on left/right
        Region region(rect);
        rect.top = std::floor(
            static_cast<float>(((rect.top + rect.bottom) / 2.0) - 0.5));
        rect.bottom = rect.top + 1;
        region.exclude(rect);
        view->set_high_color(background);
        view->fill_region(&region);
      }

      Point dot = rect.left_top();
      const Point stop = rect.right_top();
      std::int32_t num = 1;
      // NewGUI: from 2^24 on a float has no next whole number; adding 1 leaves
      // the position where it is, and the dots end there
      float drawn = -std::numeric_limits<float>::infinity();
      while (dot.x <= stop.x && dot.x > drawn) {
        RgbColor col1{};
        RgbColor col2{};
        switch (num) {
          case 1:
            col1 = background;
            col2 = background;
            break;
          case 2:
            col1 = shadow;
            col2 = background;
            break;
          case 3:
          default:
            col1 = background;
            col2 = light;
            num = 0;
            break;
        }
        view->set_high_color(col1);
        view->stroke_line(dot, dot, Pattern::solid_high);
        view->set_high_color(col2);
        dot.y++;
        view->stroke_line(dot, dot, Pattern::solid_high);
        dot.y -= 1.0F;
        // next pixel
        num++;
        drawn = dot.x;
        dot.x++;
      }
    }
  }
};

}  // namespace ngui::compat
