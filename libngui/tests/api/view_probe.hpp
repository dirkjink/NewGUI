/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of View share: a view that records its hooks and
// drawing, and the environment it is drawn in.

#include "support/fixed_text_system.hpp"
#include "support/stack_layout.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::test {

// A view that counts its draw() calls and fills a red square, and records
// its frame events.
class Probe : public View {
 public:
  Probe(gfx::Rect frame, std::string_view name,
        ResizingMode mode = follow_left_top,
        ViewFlags flags = ViewFlag::will_draw)
      : View(frame, name, mode, flags) {}

  ~Probe() override {
    if (destroyed != nullptr) {
      *destroyed = true;
    }
  }
  Probe(const Probe&) = delete;
  Probe& operator=(const Probe&) = delete;
  Probe(Probe&&) = delete;
  Probe& operator=(Probe&&) = delete;

  void draw(look::DrawContext& context) override {
    draws++;
    if (counted_draws != nullptr) {
      (*counted_draws)++;
    }
    context.canvas.fill_rect({1, 1, 3, 3}, gfx::Paint{.color = {1, 0, 0, 1}});
  }

  void draw_after_children(look::DrawContext& context) override {
    context.canvas.stroke_rect(bounds(), gfx::Paint{.color = {0, 0, 1, 1}});
  }

  void frame_moved(gfx::Point where) override {
    events.push_back("moved " + std::to_string(static_cast<int>(where.x)) +
                     "," + std::to_string(static_cast<int>(where.y)));
  }

  void frame_resized(float width, float height) override {
    events.push_back("resized " + std::to_string(static_cast<int>(width)) +
                     "x" + std::to_string(static_cast<int>(height)));
  }

  int draws = 0;
  // the draws counted outside, where they outlive the view
  int* counted_draws = nullptr;
  bool* destroyed = nullptr;
  std::vector<std::string> events;
};

struct Environment {
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
};

}  // namespace ngui::test
