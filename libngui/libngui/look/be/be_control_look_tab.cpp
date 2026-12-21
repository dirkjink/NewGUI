/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), the part of BeControlLook that draws the tabs: the tab
 * frame, the active and the inactive tab, and the splitter.
 *
 * The rest of the class is in be_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Marc Flerackers, mflerackers@androme.be
 *      François Revol, revol@free.fr
 *      John Scipione, jscipione@gmail.com
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 */

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include <cmath>
#include <cstdint>

namespace ngui::compat {

void BeControlLook::draw_tab_frame(CompatView* view, Rect& rect,
                                   const Rect& /* updateRect*/,
                                   const RgbColor& base,
                                   look::ControlStateFlags /* flags*/,
                                   look::BorderFlags /* borders*/,
                                   BorderStyle /* borderStyle*/,
                                   look::Border side) {
  view->set_high_color(base);
  view->fill_rect(rect);

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);

  view->begin_line_array(1);

  switch (side) {
    case look::Border::left:
      view->add_line(Point(rect.right, rect.top),
                     Point(rect.right, rect.bottom), lightenmax);
      break;

    case look::Border::right:
      view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                     lightenmax);
      break;

    default:
    case look::Border::top:
      view->add_line(Point(rect.left, rect.bottom),
                     Point(rect.right, rect.bottom), lightenmax);
      break;

    case look::Border::bottom:
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     lightenmax);
      break;
  }

  view->end_line_array();
}

void BeControlLook::draw_active_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags /* borders*/,
    look::Border side, std::int32_t /*unused*/, std::int32_t /*unused*/,
    std::int32_t /*unused*/, std::int32_t /*unused*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // clip draw rect to rect plus 2px
  view->clip_to_rect(rect.inset_by_copy(-2, -2));

  // set colors and draw

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  const RgbColor darken4 = tint_color(base, look::darken4_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->set_high_color(darkenmax);
  view->set_low_color(base);

  view->begin_line_array(12);

  switch (side) {
    case look::Border::left:
      // before going left
      view->add_line(Point(rect.right - 1, rect.top - 1),
                     Point(rect.right - 1, rect.top - 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.top),
                     Point(rect.right - 3, rect.top), lightenmax);

      // going left
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.left + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.left + 2, rect.top + 2),
                     Point(rect.left + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 1, rect.top + 3),
                     Point(rect.left + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.left, rect.top + 5),
                     Point(rect.left, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.left + 2, rect.bottom - 2),
                     Point(rect.left + 3, rect.bottom - 2), darken4);

      // going right
      view->add_line(Point(rect.left + 4, rect.bottom - 1),
                     Point(rect.right - 4, rect.bottom - 1), darken4);

      // after going right
      view->add_line(Point(rect.right - 3, rect.bottom),
                     Point(rect.right - 2, rect.bottom), darken4);
      view->add_line(Point(rect.right - 1, rect.bottom + 1),
                     Point(rect.right - 1, rect.bottom + 1), darken4);
      view->add_line(Point(rect.right, rect.bottom + 2),
                     Point(rect.right, rect.bottom + 2), darken4);
      break;

    case look::Border::right:
      // before going right
      view->add_line(Point(rect.left - 1, rect.top - 1),
                     Point(rect.left - 1, rect.top - 1), lightenmax);
      view->add_line(Point(rect.left - 2, rect.top),
                     Point(rect.left - 3, rect.top), lightenmax);

      // going right
      view->add_line(Point(rect.left - 4, rect.top + 1),
                     Point(rect.right + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.right + 2, rect.top + 2),
                     Point(rect.right + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.right + 1, rect.top + 3),
                     Point(rect.right + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.right, rect.top + 5),
                     Point(rect.right, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.right + 1, rect.bottom - 4),
                     Point(rect.right + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.right + 2, rect.bottom - 2),
                     Point(rect.right + 3, rect.bottom - 2), darken4);

      // going left
      view->add_line(Point(rect.right + 4, rect.bottom - 1),
                     Point(rect.left - 4, rect.bottom - 1), darken4);

      // after going left
      view->add_line(Point(rect.left - 3, rect.bottom),
                     Point(rect.left - 2, rect.bottom), darken4);
      view->add_line(Point(rect.left - 1, rect.bottom + 1),
                     Point(rect.left - 1, rect.bottom + 1), darken4);
      view->add_line(Point(rect.left, rect.bottom + 2),
                     Point(rect.left, rect.bottom + 2), darken4);
      break;

    default:
    case look::Border::top:
      // before going up
      view->add_line(Point(rect.left - 1, rect.bottom - 1),
                     Point(rect.left - 1, rect.bottom - 1), lightenmax);
      view->add_line(Point(rect.left, rect.bottom - 2),
                     Point(rect.left, rect.bottom - 3), lightenmax);

      // going up
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.top + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.top + 4),
                     Point(rect.left + 2, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.top + 1),
                     Point(rect.left + 4, rect.top + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.top),
                     Point(rect.right - 5, rect.top), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.right - 3, rect.top + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.top + 2),
                     Point(rect.right - 2, rect.top + 3), darken4);

      // going down
      view->add_line(Point(rect.right - 1, rect.top + 4),
                     Point(rect.right - 1, rect.bottom - 4), darken4);

      // after going down
      view->add_line(Point(rect.right, rect.bottom - 3),
                     Point(rect.right, rect.bottom - 2), darken4);
      view->add_line(Point(rect.right + 1, rect.bottom - 1),
                     Point(rect.right + 1, rect.bottom - 1), darken4);
      view->add_line(Point(rect.right + 2, rect.bottom),
                     Point(rect.right + 2, rect.bottom), darken4);
      break;

    case look::Border::bottom:
      // before going down
      view->add_line(Point(rect.left - 1, rect.top - 1),
                     Point(rect.left - 1, rect.top - 1), lightenmax);
      view->add_line(Point(rect.left, rect.top - 2),
                     Point(rect.left, rect.top - 3), lightenmax);

      // going down
      view->add_line(Point(rect.left + 1, rect.top - 4),
                     Point(rect.left + 1, rect.bottom + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.bottom + 4),
                     Point(rect.left + 2, rect.bottom + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.bottom + 1),
                     Point(rect.left + 4, rect.bottom + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.bottom),
                     Point(rect.right - 5, rect.bottom), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.bottom + 1),
                     Point(rect.right - 3, rect.bottom + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.bottom + 2),
                     Point(rect.right - 2, rect.bottom + 3), darken4);

      // going up
      view->add_line(Point(rect.right - 1, rect.bottom + 4),
                     Point(rect.right - 1, rect.top - 4), darken4);

      // after going up
      view->add_line(Point(rect.right, rect.top - 3),
                     Point(rect.right, rect.top - 2), darken4);
      view->add_line(Point(rect.right + 1, rect.top - 1),
                     Point(rect.right + 1, rect.top - 1), darken4);
      view->add_line(Point(rect.right + 2, rect.top),
                     Point(rect.right + 2, rect.top), darken4);
      break;
  }
  view->end_line_array();

  // undraw white line
  view->begin_line_array(1);
  switch (side) {
    case look::Border::left:
      view->add_line(Point(rect.right, rect.top - 1),
                     Point(rect.right, rect.bottom + 1), base);
      break;

    case look::Border::right:
      view->add_line(Point(rect.left, rect.top - 1),
                     Point(rect.left, rect.bottom + 1), base);
      break;

    default:
    case look::Border::top:
      view->add_line(Point(rect.left - 1, rect.bottom),
                     Point(rect.right + 1, rect.bottom), base);
      break;

    case look::Border::bottom:
      view->add_line(Point(rect.left - 1, rect.top),
                     Point(rect.right + 1, rect.top), base);
      break;
  }
  view->end_line_array();

  // inset rect for view contents
  rect.inset_by(2, 2);

  view->pop_state();
}

void BeControlLook::draw_inactive_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags /* borders*/,
    look::Border side, std::int32_t index, std::int32_t selected,
    std::int32_t first, std::int32_t /* last*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const bool is_first = index == first;
  // NewGUI: not `selected - 1`, which overflows for the least int32
  const bool is_full = static_cast<std::int64_t>(index) + 1 !=
                       static_cast<std::int64_t>(selected);

  view->push_state();

  // clip draw rect to rect plus 2px
  view->clip_to_rect(rect.inset_by_copy(-2, -2));

  // set colors and draw

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  const RgbColor darken4 = tint_color(base, look::darken4_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->set_high_color(darkenmax);
  view->set_low_color(base);

  view->begin_line_array(12);

  switch (side) {
    case look::Border::left:
      // only draw if first tab is unselected
      if (is_first) {
        // before going left
        view->add_line(Point(rect.right - 1, rect.top - 1),
                       Point(rect.right - 1, rect.top - 1), lightenmax);
        view->add_line(Point(rect.right - 2, rect.top),
                       Point(rect.right - 3, rect.top), lightenmax);
      }

      // going left
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.left + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.left + 2, rect.top + 2),
                     Point(rect.left + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 1, rect.top + 3),
                     Point(rect.left + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.left, rect.top + 5),
                     Point(rect.left, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.left + 2, rect.bottom - 2),
                     Point(rect.left + 3, rect.bottom - 2), darken4);

      // going right
      view->add_line(Point(rect.left + 4, rect.bottom - 1),
                     Point(rect.right - 4, rect.bottom - 1), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going right
        view->add_line(Point(rect.right - 3, rect.bottom),
                       Point(rect.right - 2, rect.bottom), darken4);
        view->add_line(Point(rect.right - 1, rect.bottom + 1),
                       Point(rect.right - 1, rect.bottom + 1), darken4);
      }
      break;

    case look::Border::right:
      // only draw if first tab is unselected
      if (is_first) {
        // before going right
        view->add_line(Point(rect.left - 1, rect.top - 1),
                       Point(rect.left - 1, rect.top - 1), lightenmax);
        view->add_line(Point(rect.left - 2, rect.top),
                       Point(rect.left - 3, rect.top), lightenmax);
      }

      // going right
      view->add_line(Point(rect.left - 4, rect.top + 1),
                     Point(rect.right + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.right + 2, rect.top + 2),
                     Point(rect.right + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.right + 1, rect.top + 3),
                     Point(rect.right + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.right, rect.top + 5),
                     Point(rect.right, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.right + 1, rect.bottom - 4),
                     Point(rect.right + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.right + 2, rect.bottom - 2),
                     Point(rect.right + 3, rect.bottom - 2), darken4);

      // going left
      view->add_line(Point(rect.right + 4, rect.bottom - 1),
                     Point(rect.left - 4, rect.bottom - 1), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going left
        view->add_line(Point(rect.left - 3, rect.bottom),
                       Point(rect.left - 2, rect.bottom), darken4);
        view->add_line(Point(rect.left - 1, rect.bottom + 1),
                       Point(rect.left - 1, rect.bottom + 1), darken4);
      }
      break;

    default:
    case look::Border::top:
      // only draw if first tab is unselected
      if (is_first) {
        // before going up
        view->add_line(Point(rect.left - 1, rect.bottom - 1),
                       Point(rect.left - 1, rect.bottom - 1), lightenmax);
        view->add_line(Point(rect.left, rect.bottom - 2),
                       Point(rect.left, rect.bottom - 3), lightenmax);
        ;
      }

      // going up
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.top + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.top + 4),
                     Point(rect.left + 2, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.top + 1),
                     Point(rect.left + 4, rect.top + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.top),
                     Point(rect.right - 5, rect.top), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.right - 3, rect.top + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.top + 2),
                     Point(rect.right - 2, rect.top + 3), darken4);

      // going down
      view->add_line(Point(rect.right - 1, rect.top + 4),
                     Point(rect.right - 1, rect.bottom - 4), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going down
        view->add_line(Point(rect.right, rect.bottom - 3),
                       Point(rect.right, rect.bottom - 2), darken4);
        view->add_line(Point(rect.right + 1, rect.bottom - 1),
                       Point(rect.right + 1, rect.bottom - 1), darken4);
      }
      break;

    case look::Border::bottom:
      // only draw if first tab is unselected
      if (is_first) {
        // before going down
        view->add_line(Point(rect.left - 1, rect.top - 1),
                       Point(rect.left - 1, rect.top - 1), lightenmax);
        view->add_line(Point(rect.left, rect.top - 2),
                       Point(rect.left, rect.top - 3), lightenmax);
      }

      // before going down
      view->add_line(Point(rect.left + 1, rect.top - 4),
                     Point(rect.left + 1, rect.bottom + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.bottom + 4),
                     Point(rect.left + 2, rect.bottom + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.bottom + 1),
                     Point(rect.left + 4, rect.bottom + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.bottom),
                     Point(rect.right - 5, rect.bottom), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.bottom + 1),
                     Point(rect.right - 3, rect.bottom + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.bottom + 2),
                     Point(rect.right - 2, rect.bottom + 3), darken4);

      // going up
      view->add_line(Point(rect.right - 1, rect.bottom + 4),
                     Point(rect.right - 1, rect.top - 4), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going up
        view->add_line(Point(rect.right, rect.top - 3),
                       Point(rect.right, rect.top - 2), darken4);
        view->add_line(Point(rect.right + 1, rect.top - 1),
                       Point(rect.right + 1, rect.top - 1), darken4);
      }
      break;
  }

  view->end_line_array();

  // inset rect for view contents
  rect.inset_by(2, 2);

  view->pop_state();
}

void BeControlLook::draw_splitter(CompatView* view, Rect& rect,
                                  const Rect& update_rect, const RgbColor& base,
                                  layout::Orientation orientation,
                                  look::ControlStateFlags flags,
                                  look::BorderFlags borders) {
  draw_dotted_splitter(*this, view, rect, update_rect, base, orientation, flags,
                       borders);
}

}  // namespace ngui::compat
