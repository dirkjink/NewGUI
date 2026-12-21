/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A view and its children recorded as their window records them, for the
// text tests of the Skia backend.

#include "rendered.hpp"
#include "support/fake_platform.hpp"
#include "support/look_variants.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/picture_button.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#if LIBNGUI_TEST_WITH_SVG
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#endif

namespace ngui::test {

using namespace ngui::gfx;

// \a view and its children as the window records them (BView::
// record_tree()): the view color, draw() in its bounds, then each child
// clipped to its frame, scrolled by its bounds' origin.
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

}  // namespace ngui::test
