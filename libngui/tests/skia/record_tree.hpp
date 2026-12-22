/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A view and its children recorded as their window records them, for the
// text tests of the Skia backend.

#include "support/look_variants.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <cstdint>

namespace ngui::test::text_skia {

using namespace ngui::gfx;

// \a view and its children much as the window records them
// (View::record_tree(), which needs a window and is private): the view color,
// draw() in its bounds with its font, then each child that is not hidden,
// clipped to its frame, scrolled by its bounds' origin. What it leaves out:
// the view's bitmap, the palette of a surface (View::child_surface()),
// draw_after_children() and views without ViewFlag::will_draw, whose draw()
// it calls. A test of one of those takes the picture of a window.
inline DisplayListRef record_tree(View& view, const text::TextSystem& text) {
  const gfx::Rect bounds = view.bounds();
  const gfx::extension::Caps caps;
  Canvas canvas(bounds);
  if (view.view_color().has_value()) {
    canvas.fill_rect(bounds, gfx::Paint{.color = *view.view_color()});
  }
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  view.draw(context);
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    View* child = view.child_at(i);
    if (child->is_hidden()) {
      continue;
    }
    const gfx::Rect frame = child->frame();
    const gfx::Rect child_bounds = child->bounds();
    canvas.save();
    canvas.clip_rect(frame);
    canvas.draw_list(record_tree(*child, text),
                     {frame.x0 - child_bounds.x0, frame.y0 - child_bounds.y0});
    canvas.restore();
  }
  return canvas.finish();
}

}  // namespace ngui::test::text_skia
