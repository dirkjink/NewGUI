/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the shapes the controls
 * are built of: frames, round corners, the edge, frame and bevel colors, and
 * the gradients.
 *
 * The rest of the class is in haiku_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/layout_utils.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/compat/private/string.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look_constants.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

namespace {

// Returns the edge color of a frame blended over its background.
RgbColor blended_edge_color(bool shadow, look::ControlStateFlags flags) {
  std::uint8_t alpha = 20;
  auto value = static_cast<std::uint8_t>(shadow ? 0 : 255);
  if (flags.has(look::ControlState::default_button)) {
    if (flags.has(look::ControlState::disabled)) {
      alpha = static_cast<std::uint8_t>(alpha * 0.3);
      value = static_cast<std::uint8_t>(value * 0.9);
    } else {
      alpha = static_cast<std::uint8_t>(alpha * 0.8);
    }
  } else {
    if (flags.has(look::ControlState::disabled)) {
      alpha = 0;
    }
  }

  return RgbColor{.red = value, .green = value, .blue = value, .alpha = alpha};
}

// Returns the edge color of a frame tinted from its base color.
RgbColor tinted_edge_color(const RgbColor& base, bool shadow,
                           look::ControlStateFlags flags) {
  float tint = shadow ? 1.0735F : 0.59F;
  if (flags.has(look::ControlState::default_button)) {
    if (flags.has(look::ControlState::disabled)) {
      tint = static_cast<float>(look::no_tint + ((tint - look::no_tint) * 0.3));
    } else {
      tint = (tint + 1.245F /* darken "< 2" */) / 2;
    }
  } else {
    if (flags.has(look::ControlState::disabled)) {
      tint = look::no_tint;
    }
  }

  return tint_color(base, tint);
}

}  // namespace

void HaikuControlLook::draw_outer_resessed_frame(CompatView* view, Rect& rect,
                                                 const RgbColor& base,
                                                 look::ControlStateFlags flags,
                                                 look::BorderFlags borders) {
  const RgbColor edge_light_color = edge_color(base, false, flags);
  const RgbColor edge_shadow_color = edge_color(base, true, flags);

  if (flags.has(look::ControlState::blend_frame)) {
    // assumes the background has already been painted
    const DrawingMode old_drawing_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, edge_shadow_color, edge_shadow_color,
               edge_light_color, edge_light_color, borders);

    view->set_drawing_mode(old_drawing_mode);
  } else {
    draw_frame(view, rect, edge_shadow_color, edge_shadow_color,
               edge_light_color, edge_light_color, borders);
  }
}

void HaikuControlLook::draw_frame(CompatView* view, Rect& rect,
                                  const RgbColor& left, const RgbColor& top,
                                  const RgbColor& right, const RgbColor& bottom,
                                  look::BorderFlags borders) {
  view->begin_line_array(4);

  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   left);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   top);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                   right);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }

  view->end_line_array();
}

void HaikuControlLook::draw_frame(CompatView* view, Rect& rect,
                                  const RgbColor& left, const RgbColor& top,
                                  const RgbColor& right, const RgbColor& bottom,
                                  const RgbColor& right_top,
                                  const RgbColor& left_bottom,
                                  look::BorderFlags borders) {
  view->begin_line_array(6);

  if (borders.has(look::Border::top)) {
    if (borders.has(look::Border::right)) {
      view->add_line(Point(rect.left, rect.top),
                     Point(rect.right - 1, rect.top), top);
      view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.top),
                     right_top);
    } else {
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     top);
    }
    rect.top++;
  }

  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.top),
                   Point(rect.left, rect.bottom - 1), left);
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.bottom),
                   left_bottom);
    rect.left++;
  }

  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }

  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.bottom), Point(rect.right, rect.top),
                   right);
    rect.right--;
  }

  view->end_line_array();
}

void HaikuControlLook::draw_round_corner_left_top(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color, const RgbColor& bevel_color,
    const GradientLinear& fill_gradient) {
  draw_round_corner_frame_left_top(view, corner_rect, update_rect, background,
                                   edge_color, frame_color);
  draw_round_corner_background_left_top(view, corner_rect, update_rect,
                                        bevel_color, fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_left_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  view->set_high_color(edge_color);
  view->fill_ellipse(ellipse_rect);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.left++;
  corner_rect.top++;
  view->set_high_color(frame_color);
  view->fill_ellipse(ellipse_rect);

  // prepare for bevel
  corner_rect.left++;
  corner_rect.top++;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_left_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_color, const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  // bevel
  view->set_high_color(bevel_color);
  view->fill_ellipse(ellipse_rect);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_right_top(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_top_color,
    const RgbColor& edge_right_color, const RgbColor& frame_top_color,
    const RgbColor& frame_right_color, const RgbColor& bevel_top_color,
    const RgbColor& bevel_right_color, const GradientLinear& fill_gradient) {
  draw_round_corner_frame_right_top(view, corner_rect, update_rect, background,
                                    edge_top_color, edge_right_color,
                                    frame_top_color, frame_right_color);
  draw_round_corner_background_right_top(view, corner_rect, update_rect,
                                         bevel_top_color, bevel_right_color,
                                         fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_right_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_top_color,
    const RgbColor& edge_right_color, const RgbColor& frame_top_color,
    const RgbColor& frame_right_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  GradientLinear gradient;
  gradient.add_color(edge_top_color, 0);
  gradient.add_color(edge_right_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.right--;
  corner_rect.top++;
  if (frame_top_color == frame_right_color) {
    view->set_high_color(frame_top_color);
    view->fill_ellipse(ellipse_rect);
  } else {
    gradient.set_color(0, frame_top_color);
    gradient.set_color(1, frame_right_color);
    gradient.set_start(corner_rect.left_top());
    gradient.set_end(corner_rect.right_bottom());
    view->fill_ellipse(ellipse_rect, gradient);
  }

  // prepare for bevel
  corner_rect.right--;
  corner_rect.top++;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_right_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_top_color, const RgbColor& bevel_right_color,
    const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  // bevel
  GradientLinear gradient;
  gradient.add_color(bevel_top_color, 0);
  gradient.add_color(bevel_right_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_left_color,
    const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
    const RgbColor& frame_bottom_color, const RgbColor& bevel_left_color,
    const RgbColor& bevel_bottom_color, const GradientLinear& fill_gradient) {
  draw_round_corner_frame_left_bottom(
      view, corner_rect, update_rect, background, edge_left_color,
      edge_bottom_color, frame_left_color, frame_bottom_color);
  draw_round_corner_background_left_bottom(view, corner_rect, update_rect,
                                           bevel_left_color, bevel_bottom_color,
                                           fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_left_color,
    const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
    const RgbColor& frame_bottom_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  GradientLinear gradient;
  gradient.add_color(edge_left_color, 0);
  gradient.add_color(edge_bottom_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.left++;
  corner_rect.bottom--;
  if (frame_left_color == frame_bottom_color) {
    view->set_high_color(frame_left_color);
    view->fill_ellipse(ellipse_rect);
  } else {
    gradient.set_color(0, frame_left_color);
    gradient.set_color(1, frame_bottom_color);
    gradient.set_start(corner_rect.left_top());
    gradient.set_end(corner_rect.right_bottom());
    view->fill_ellipse(ellipse_rect, gradient);
  }

  // prepare for bevel
  corner_rect.left++;
  corner_rect.bottom--;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_left_color, const RgbColor& bevel_bottom_color,
    const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  // bevel
  GradientLinear gradient;
  gradient.add_color(bevel_left_color, 0);
  gradient.add_color(bevel_bottom_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color, const RgbColor& bevel_color,
    const GradientLinear& fill_gradient) {
  draw_round_corner_frame_right_bottom(view, corner_rect, update_rect,
                                       background, edge_color, frame_color);
  draw_round_corner_background_right_bottom(view, corner_rect, update_rect,
                                            bevel_color, fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  view->set_high_color(edge_color);
  view->fill_ellipse(ellipse_rect);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.right--;
  corner_rect.bottom--;
  view->set_high_color(frame_color);
  view->fill_ellipse(ellipse_rect);

  // prepare for bevel
  corner_rect.right--;
  corner_rect.bottom--;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_color, const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  // bevel
  view->set_high_color(bevel_color);
  view->fill_ellipse(ellipse_rect);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

RgbColor HaikuControlLook::edge_color(const RgbColor& base, bool shadow,
                                      look::ControlStateFlags flags) {
  RgbColor edge_color{};

  if (flags.has(look::ControlState::blend_frame)) {
    edge_color = blended_edge_color(shadow, flags);
  } else {
    edge_color = tinted_edge_color(base, shadow, flags);
  }

  return edge_color;
}

RgbColor HaikuControlLook::frame_light_color(const RgbColor& base,
                                             look::ControlStateFlags flags) {
  if (flags.has(look::ControlState::focused)) {
    return ui_color(look::ColorRole::keyboard_navigation);
  }

  if (flags.has(look::ControlState::activated)) {
    return frame_shadow_color(
        base, flags & ~look::ControlStateFlags(look::ControlState::activated));
  }

  RgbColor frame_light_color{};

  if (flags.has(look::ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    frame_light_color = tint_color(base, 1.145F);

    if (flags.has(look::ControlState::default_button)) {
      frame_light_color = tint_color(frame_light_color, 1.14F);
    }
  } else {
    if (flags.has(look::ControlState::blend_frame)) {
      frame_light_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 75};
    } else {
      frame_light_color = tint_color(base, 1.35F);
    }

    if (flags.has(look::ControlState::default_button)) {
      frame_light_color = tint_color(frame_light_color, 1.35F);
    }
  }

  return frame_light_color;
}

RgbColor HaikuControlLook::frame_shadow_color(const RgbColor& base,
                                              look::ControlStateFlags flags) {
  if (flags.has(look::ControlState::focused)) {
    return ui_color(look::ColorRole::keyboard_navigation);
  }

  if (flags.has(look::ControlState::activated)) {
    return frame_light_color(
        base, flags & ~look::ControlStateFlags(look::ControlState::activated));
  }

  RgbColor frame_shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    frame_shadow_color = tint_color(base, 1.26F);

    if (flags.has(look::ControlState::default_button)) {
      frame_shadow_color = tint_color(base, 1.145F);
      frame_shadow_color = tint_color(frame_shadow_color, 1.12F);
    }
  } else {
    if (flags.has(look::ControlState::default_button)) {
      if (flags.has(look::ControlState::blend_frame)) {
        frame_shadow_color =
            RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 75};
      } else {
        frame_shadow_color = tint_color(base, 1.33F);
      }

      frame_shadow_color = tint_color(frame_shadow_color, 1.5);
    } else {
      if (flags.has(look::ControlState::blend_frame)) {
        frame_shadow_color =
            RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 95};
      } else {
        frame_shadow_color = tint_color(base, 1.485F);
      }
    }
  }

  return frame_shadow_color;
}

RgbColor HaikuControlLook::bevel_light_color(const RgbColor& base,
                                             look::ControlStateFlags flags) {
  RgbColor bevel_light_color{};

  if (flags.has(look::ControlState::activated)) {
    bevel_light_color = tint_color(base, 1.17F);
  } else if (flags.has(look::ControlState::disabled)) {
    bevel_light_color = tint_color(base, look::lighten1_tint);
  } else {
    bevel_light_color = tint_color(base, 0.2F);
  }

  return bevel_light_color;
}

RgbColor HaikuControlLook::bevel_shadow_color(const RgbColor& base,
                                              look::ControlStateFlags flags) {
  RgbColor bevel_shadow_color{};

  if (flags.has(look::ControlState::activated)) {
    bevel_shadow_color = tint_color(base, 1.17F);
  } else if (flags.has(look::ControlState::disabled)) {
    bevel_shadow_color = base;
  } else {
    bevel_shadow_color = tint_color(base, 1.105F);
  }

  return bevel_shadow_color;
}

void HaikuControlLook::fill_gradient(CompatView* view, const Rect& rect,
                                     const RgbColor& base, float top_tint,
                                     float bottom_tint,
                                     layout::Orientation orientation) {
  GradientLinear gradient;
  make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  view->fill_rect(rect, gradient);
}

void HaikuControlLook::fill_glossy_gradient(CompatView* view, const Rect& rect,
                                            const RgbColor& base,
                                            float top_tint, float middle1_tint,
                                            float middle2_tint,
                                            float bottom_tint,
                                            layout::Orientation orientation) {
  GradientLinear gradient;
  make_glossy_gradient(gradient, rect, base, top_tint, middle1_tint,
                       middle2_tint, bottom_tint, orientation);
  view->fill_rect(rect, gradient);
}

void HaikuControlLook::make_gradient(GradientLinear& gradient, const Rect& rect,
                                     const RgbColor& base, float top_tint,
                                     float bottom_tint,
                                     layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void HaikuControlLook::make_glossy_gradient(
    GradientLinear& gradient, const Rect& rect, const RgbColor& base,
    float top_tint, float middle1_tint, float middle2_tint, float bottom_tint,
    layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, middle1_tint), 132);
  gradient.add_color(tint_color(base, middle2_tint), 136);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void HaikuControlLook::make_button_gradient(GradientLinear& gradient,
                                            Rect& rect, const RgbColor& base,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  float top_tint = 0.6F;
  float middle_tint1 = 0.75;
  float middle_tint2 = 0.9F;
  float bottom_tint = 1.01F;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 1.135F;
    bottom_tint = 1.105F;
  }

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint *= hover_tint_factor;
    middle_tint1 *= hover_tint_factor;
    middle_tint2 *= hover_tint_factor;
    bottom_tint *= hover_tint_factor;
  }

  if (flags.has(look::ControlState::activated)) {
    make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  } else {
    make_glossy_gradient(gradient, rect, base, top_tint, middle_tint1,
                         middle_tint2, bottom_tint, orientation);
  }
}

}  // namespace ngui::compat
