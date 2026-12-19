/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The ported looks (Haiku's and BeOS's) on the paths the gallery tests do not
// take: every side set, both orientations, dark base colors, the states
// clicked, flat, invalid and blend_frame, empty rectangles.

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// The fixed metrics at another font size.
class SizedText : public FixedTextSystem {
 public:
  explicit SizedText(float size) : size_(size) {}

  [[nodiscard]] float font_size(text::FontRole /*unused*/) const override {
    return size_;
  }

 private:
  float size_;
};

// The fixed metrics: size 12, ascent 9, descent 3, 7 px per byte.
const FixedTextSystem& fixed_text() {
  static const FixedTextSystem text;
  return text;
}

// A Canvas of 200 × 200 and a DrawContext over it with the default palette
// and the fixed metrics, or \a text.
class Drawing {
 public:
  Drawing() : Drawing(fixed_text()) {}

  explicit Drawing(const text::TextSystem& text)
      : canvas_({0, 0, 200, 200}),
        context_{.canvas = canvas_,
                 .caps = caps_,
                 .palette = look::Palette::light(),
                 .text = text,
                 .scale = 1} {}

  look::DrawContext& context() { return context_; }

  gfx::DisplayListRef finish() { return canvas_.finish(); }

 private:
  gfx::Canvas canvas_;
  const gfx::extension::Caps caps_;
  look::DrawContext context_;
};

// How often \a part occurs in \a text.
std::size_t count(const std::string& text, const std::string& part) {
  std::size_t found = 0;
  for (std::size_t at = text.find(part); at != std::string::npos;
       at = text.find(part, at + part.size())) {
    found++;
  }
  return found;
}

// The numbers behind the first \a key in \a dump, up to the closing
// bracket or parenthesis.
std::vector<float> numbers_after(const std::string& dump,
                                 const std::string& key) {
  std::vector<float> numbers;
  const std::size_t start = dump.find(key);
  if (start == std::string::npos) {
    return numbers;
  }
  const std::size_t from = start + key.size();
  const std::size_t end = dump.find_first_of(")]", from);
  std::istringstream in(dump.substr(from, end - from));
  for (float value = 0; in >> value;) {
    numbers.push_back(value);
  }
  return numbers;
}

// The ported looks.
std::vector<std::shared_ptr<const look::ControlLook>> ported_looks() {
  std::vector<std::shared_ptr<const look::ControlLook>> looks;
  looks.push_back(look::create_haiku_look());
  looks.push_back(look::create_be_look());
  return looks;
}

// A drawing method of a look that takes its rectangle and returns the
// rectangle left for the content.
struct Call {
  const char* name;
  std::function<void(look::DrawContext&, gfx::Rect&)> draw;
};

// The methods with a rectangle in, with \a borders, \a orientation and
// \a flags on \a base.
std::vector<Call> calls_with(const look::ControlLook& look,
                             look::BorderFlags borders,
                             layout::Orientation orientation,
                             look::ControlStateFlags flags,
                             const gfx::Color& base) {
  const gfx::Color text{0, 0, 0, 1};
  return {
      {.name = "draw_button_frame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_frame(c, r, base, base, flags, borders);
           }},
      {.name = "draw_button_frame radius",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_frame(c, r, 4, base, base, flags, borders);
           }},
      {.name = "draw_button_frame radii",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_frame(c, r, 1, 2, 3, 4, base, base, flags,
                                    borders);
           }},
      {.name = "draw_button_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_background(c, r, base, flags, borders,
                                         orientation);
           }},
      {.name = "draw_button_background radius",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_background(c, r, 4, base, flags, borders,
                                         orientation);
           }},
      {.name = "draw_button_background radii",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_background(c, r, 1, 2, 3, 4, base, flags, borders,
                                         orientation);
           }},
      {.name = "draw_button_with_pop_up_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_with_pop_up_background(c, r, base, flags, borders,
                                                     orientation);
           }},
      {.name = "draw_button_with_pop_up_background radius",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_with_pop_up_background(c, r, 4, base, flags,
                                                     borders, orientation);
           }},
      {.name = "draw_button_with_pop_up_background radii",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_button_with_pop_up_background(
                 c, r, 1, 2, 3, 4, base, flags, borders, orientation);
           }},
      {.name = "draw_menu_bar_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_bar_background(c, r, base, flags, borders);
           }},
      {.name = "draw_menu_field_frame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_field_frame(c, r, base, base, flags, borders);
           }},
      {.name = "draw_menu_field_frame radii",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_field_frame(c, r, 1, 2, 3, 4, base, base, flags,
                                        borders);
           }},
      {.name = "draw_menu_field_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_field_background(c, r, base, flags, borders);
           }},
      {.name = "draw_menu_field_background pop-up",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_field_background(c, r, 1, 2, 3, 4, base, true,
                                             flags);
           }},
      {.name = "draw_menu_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_background(c, r, base, flags, borders);
           }},
      {.name = "draw_menu_item_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_menu_item_background(c, r, base, flags, borders);
           }},
      {.name = "draw_status_bar",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_status_bar(c, r, base, text, r.x0 + (r.width() / 2));
           }},
      {.name = "draw_status_bar empty",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_status_bar(c, r, base, text, r.x0);
           }},
      {.name = "draw_status_bar full",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_status_bar(c, r, base, text, r.x1);
           }},
      {.name = "draw_scroll_bar_thumb plain",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_bar_thumb(c, r, base, flags, orientation,
                                        look::KnobStyle::none);
           }},
      {.name = "draw_check_box",
       .draw = [=, &look](
                   look::DrawContext& c,
                   gfx::Rect& r) { look.draw_check_box(c, r, base, flags); }},
      {.name = "draw_radio_button",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_radio_button(c, r, base, flags);
           }},
      {.name = "draw_scroll_bar_background",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_bar_background(c, r, base, flags, orientation);
           }},
      {.name = "draw_scroll_bar_thumb dots",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_bar_thumb(c, r, base, flags, orientation,
                                        look::KnobStyle::dots);
           }},
      {.name = "draw_scroll_bar_thumb lines",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_bar_thumb(c, r, base, flags, orientation,
                                        look::KnobStyle::lines);
           }},
      {.name = "draw_scroll_view_frame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_view_frame(c, r, {}, {}, base, BorderStyle::fancy,
                                         flags, borders);
           }},
      {.name = "draw_scroll_view_frame none",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_view_frame(c, r, {}, {}, base, BorderStyle::none,
                                         flags, borders);
           }},
      {.name = "draw_arrow_shape",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_arrow_shape(c, r, base, look::ArrowDirection::down,
                                   flags);
           }},
      {.name = "draw_slider_bar",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_slider_bar(c, r, base, text, base, 0.5F, flags,
                                  orientation);
           }},
      {.name = "draw_slider_thumb",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_slider_thumb(c, r, base, flags, orientation);
           }},
      {.name = "draw_slider_triangle",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_slider_triangle(c, r, base, flags, orientation);
           }},
      {.name = "draw_slider_hash_marks top",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_slider_hash_marks(c, r, base, 5,
                                         HashMarkLocation::top_or_left, flags,
                                         orientation);
           }},
      {.name = "draw_slider_hash_marks bottom",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_slider_hash_marks(c, r, base, 5,
                                         HashMarkLocation::bottom_or_right,
                                         flags, orientation);
           }},
      {.name = "draw_tab_frame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_tab_frame(c, r, base, flags, borders, BorderStyle::plain,
                                 look::Border::left);
           }},
      {.name = "draw_active_tab",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_active_tab(c, r, base, flags, borders,
                                  look::Border::right, 1, 1, 0, 2);
           }},
      {.name = "draw_inactive_tab",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_inactive_tab(c, r, base, flags, borders,
                                    look::Border::bottom, 0, 1, 0, 2);
           }},
      {.name = "draw_splitter",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_splitter(c, r, base, orientation, flags, borders);
           }},
      {.name = "draw_border fancy",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_border(c, r, base, BorderStyle::fancy, flags, borders);
           }},
      {.name = "draw_border plain",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_border(c, r, base, BorderStyle::plain, flags, borders);
           }},
      {.name = "draw_raised_border",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_raised_border(c, r, base, flags, borders);
           }},
      {.name = "draw_group_frame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_group_frame(c, r, base, borders);
           }},
      {.name = "draw_text_control_border",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_text_control_border(c, r, base, flags, borders);
           }},
      {.name = "draw_tab_content_frame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_tab_content_frame(c, r, base, borders);
           }},
      {.name = "draw_switch",
       .draw = [=, &look](
                   look::DrawContext& c,
                   gfx::Rect& r) { look.draw_switch(c, r, base, flags); }},
      {.name = "draw_stepper_button",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_stepper_button(c, r, base, flags,
                                      look::ArrowDirection::up);
           }},
      {.name = "draw_scroll_bar_button",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_bar_button(c, r, base, text, flags,
                                         look::ArrowDirection::left,
                                         orientation);
           }},
      {.name = "draw_scroll_bar_border",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_scroll_bar_border(c, r, base, flags, orientation);
           }},
      {.name = "draw_slider_bar one fill",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_slider_bar(c, r, base, text, flags, orientation);
           }},
      {.name = "draw_scroll_view_frame with both bars",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             const gfx::Rect vertical{r.x1 - 14, r.y0, r.x1, r.y1 - 14};
             const gfx::Rect horizontal{r.x0, r.y1 - 14, r.x1 - 14, r.y1};
             look.draw_scroll_view_frame(c, r, vertical, horizontal, base,
                                         BorderStyle::fancy, flags, borders);
           }},
      {.name = "draw_scroll_view_frame plain with a bar",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             const gfx::Rect vertical{r.x1 - 14, r.y0, r.x1, r.y1};
             look.draw_scroll_view_frame(c, r, vertical, {}, base,
                                         BorderStyle::plain, flags, borders);
           }},
      {.name = "draw_scroll_view_frame none with both bars",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             const gfx::Rect vertical{r.x1 - 14, r.y0, r.x1, r.y1 - 14};
             const gfx::Rect horizontal{r.x0, r.y1 - 14, r.x1 - 14, r.y1};
             look.draw_scroll_view_frame(c, r, vertical, horizontal, base,
                                         BorderStyle::none, flags, borders);
           }},
      {.name = "draw_border none",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_border(c, r, base, BorderStyle::none, flags, borders);
           }},
      {.name = "draw_tabs on every side",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             // the content rectangles of the tabs stay unused: r is kept
             const gfx::Rect start = r;
             for (const look::Border side :
                  {look::Border::top, look::Border::bottom, look::Border::left,
                   look::Border::right}) {
               for (const BorderStyle style :
                    {BorderStyle::plain, BorderStyle::fancy,
                     BorderStyle::none}) {
                 gfx::Rect frame = start;
                 look.draw_tab_frame(c, frame, base, flags, borders, style,
                                     side);
               }
               gfx::Rect active = start;
               look.draw_active_tab(c, active, base, flags, borders, side, 1, 1,
                                    0, 2);
               gfx::Rect inactive = start;
               look.draw_inactive_tab(c, inactive, base, flags, borders, side,
                                      0, 1, 0, 2);
             }
           }},
      {.name = "draw_label",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r) {
             look.draw_label(c, "Label", r, base, flags);
           }},
  };
}

// No flags, every single flag and the mixes that change the drawing.
std::vector<look::ControlStateFlags> all_states() {
  using look::ControlState;
  return {{},
          ControlState::focused,
          ControlState::clicked,
          ControlState::activated,
          ControlState::hover,
          ControlState::disabled,
          ControlState::default_button,
          ControlState::ignore_outline,
          ControlState::partially_activated,
          ControlState::flat,
          ControlState::invalid,
          ControlState::is_control,
          ControlState::blend_frame,
          ControlState::clicked | ControlState::activated,
          ControlState::clicked | ControlState::disabled,
          ControlState::flat | ControlState::hover | ControlState::disabled,
          ControlState::flat | ControlState::focused,
          ControlState::flat | ControlState::activated,
          ControlState::blend_frame | ControlState::default_button,
          ControlState::blend_frame | ControlState::disabled,
          ControlState::blend_frame | ControlState::default_button |
              ControlState::disabled,
          ControlState::blend_frame | ControlState::activated,
          ControlState::default_button | ControlState::disabled,
          ControlState::focused | ControlState::activated,
          ControlState::focused | ControlState::disabled,
          ControlState::hover | ControlState::activated,
          ControlState::partially_activated | ControlState::disabled,
          ControlState::partially_activated | ControlState::clicked,
          ControlState::invalid | ControlState::focused};
}

// Calls \a call on a wide, a tall, a 2-pixel thin and a 1 × 1 rectangle:
// the rectangle for the content must stay finite, and on the wide and the
// tall one inside the one it was given; if \a must_draw, the call must
// also record operations there. \a what names the call in failures.
void expect_content_inside(const std::string& what, const Call& call,
                           bool must_draw) {
  for (const gfx::Rect& start :
       {gfx::Rect{10, 10, 110, 50}, gfx::Rect{10, 10, 24, 150},
        gfx::Rect{10, 10, 110, 12}, gfx::Rect{10, 10, 11, 11}}) {
    // When
    Drawing drawing;
    gfx::Rect rect = start;
    call.draw(drawing.context(), rect);
    const gfx::DisplayListRef list = drawing.finish();

    // Then
    EXPECT_TRUE(rect.is_finite()) << what;
    if (start.height() <= 2 || start.width() <= 1) {
      continue;
    }
    if (must_draw) {
      EXPECT_GT(list->op_count(), 0U) << what;
    }
    EXPECT_TRUE(rect.x0 >= start.x0 && rect.y0 >= start.y0 &&
                rect.x1 <= start.x1 && rect.y1 <= start.y1)
        << what;
  }
}

TEST(PortedLookPathsTest, EveryStateKeepsTheContentInsideTheRectangle) {
  // What is tested: Every drawing method of the Haiku and the BeOS look that
  // takes a rectangle, in every single state and the mixes that change the
  // drawing (clicked, flat, invalid, blend_frame, ...), in both
  // orientations, on the panel color and (horizontally) on a dark color,
  // on a wide, a tall, a 2-pixel thin and a 1 × 1 rectangle.
  // Success criteria: The rectangle for the content stays finite. On the
  // wide and the tall rectangle each call records operations (a border of
  // style none nothing at all) and leaves the rectangle for the content
  // inside the rectangle it was given.
  // Why it matters: Controls lay out their content in the rectangle the
  // look returns; a look that grew it would draw labels over the frame.
  // The ported code has a branch for each of these states (L3).
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const gfx::Color dark = gfx::Color::from_rgba8(40, 40, 48, 255);

  for (const auto& look : ported_looks()) {
    for (const layout::Orientation orientation :
         {layout::Orientation::horizontal, layout::Orientation::vertical}) {
      // the dark base horizontally only, to keep the test quick
      const std::vector<gfx::Color> bases =
          orientation == layout::Orientation::horizontal
              ? std::vector<gfx::Color>{panel, dark}
              : std::vector<gfx::Color>{panel};
      for (const look::ControlStateFlags flags : all_states()) {
        for (const gfx::Color& base : bases) {
          for (const Call& call :
               calls_with(*look, look::all_borders, orientation, flags, base)) {
            expect_content_inside(std::string(look->info().id) + " " +
                                      call.name + " flags " +
                                      std::to_string(flags.raw()),
                                  call, false);
          }
        }
      }
    }
  }
}

TEST(PortedLookPathsTest, EverySetOfSidesKeepsTheContentInside) {
  // What is tested: Every drawing method of both looks with each of the 16
  // sets of sides, with no flags, activated and as the default button, in
  // both orientations, on a wide, a tall, a 2-pixel thin and a 1 × 1
  // rectangle.
  // Success criteria: As with all sides, the rectangle for the content stays
  // finite, and on the wide and the tall rectangle inside the given one.
  // Why it matters: Joined controls leave out sides (Haiku's borders
  // argument); each left-out side takes its own branch in the bevels,
  // default button rings and tabs of the ported code.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);

  for (const auto& look : ported_looks()) {
    for (std::uint8_t sides = 0; sides < 16; sides++) {
      for (const layout::Orientation orientation :
           {layout::Orientation::horizontal, layout::Orientation::vertical}) {
        for (const look::ControlStateFlags flags :
             {look::ControlStateFlags{},
              look::ControlStateFlags(look::ControlState::activated),
              look::ControlStateFlags(look::ControlState::default_button)}) {
          for (const Call& call :
               calls_with(*look, look::BorderFlags::from_raw(sides),
                          orientation, flags, panel)) {
            // When / Then
            expect_content_inside(std::string(look->info().id) + " " +
                                      call.name + " sides " +
                                      std::to_string(sides) + " flags " +
                                      std::to_string(flags.raw()),
                                  call, false);
          }
        }
      }
    }
  }
}

TEST(PortedLookPathsTest, FramesInsetOnlyTheSidesTheyDraw) {
  // What is tested: The frames and backgrounds of the Haiku look and the
  // borders of the BeOS look with each of the 16 sets of sides.
  // Success criteria: The rectangle left for the content moves inward on
  // every side in the set and stays where it was on every other side.
  // Why it matters: Controls that join (a menu field next to a button, the
  // pages of a tab view) leave out the sides they share; the look must not
  // take room there (Haiku's borders argument).
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const auto haiku = look::create_haiku_look();
  const auto be = look::create_be_look();
  const std::vector<std::string> haiku_frames = {
      "draw_button_frame",
      "draw_button_frame radius",
      "draw_button_frame radii",
      "draw_button_background",
      "draw_button_background radius",
      "draw_button_background radii",
      "draw_menu_bar_background",
      "draw_menu_field_frame",
      "draw_menu_field_frame radii",
      "draw_menu_field_background",
      "draw_menu_background",
      "draw_menu_item_background",
      "draw_scroll_view_frame",
      "draw_border fancy",
      "draw_border plain",
      "draw_raised_border",
      "draw_group_frame",
      "draw_text_control_border",
      "draw_tab_content_frame"};
  const std::vector<std::string> be_frames = {
      "draw_border fancy", "draw_border plain", "draw_raised_border",
      "draw_group_frame", "draw_tab_content_frame"};
  const std::vector<
      std::pair<const look::ControlLook*, std::vector<std::string>>>
      cases = {{haiku.get(), haiku_frames}, {be.get(), be_frames}};

  for (const auto& [look, names] : cases) {
    for (std::uint8_t sides = 0; sides < 16; sides++) {
      const look::BorderFlags borders = look::BorderFlags::from_raw(sides);
      for (const Call& call : calls_with(
               *look, borders, layout::Orientation::horizontal, {}, panel)) {
        if (std::ranges::find(names, call.name) == names.end()) {
          continue;
        }
        // When
        Drawing drawing;
        const gfx::Rect start{10, 10, 110, 50};
        gfx::Rect rect = start;
        call.draw(drawing.context(), rect);

        // Then
        const std::string what = std::string(look->info().id) + " " +
                                 call.name + " sides " + std::to_string(sides);
        EXPECT_EQ(rect.x0 > start.x0, borders.has(look::Border::left)) << what;
        EXPECT_EQ(rect.y0 > start.y0, borders.has(look::Border::top)) << what;
        EXPECT_EQ(rect.x1 < start.x1, borders.has(look::Border::right)) << what;
        EXPECT_EQ(rect.y1 < start.y1, borders.has(look::Border::bottom))
            << what;
      }
    }
  }
}

TEST(PortedLookPathsTest, EmptyRectanglesDrawNothingButHaikusOpenFrames) {
  // What is tested: Every drawing method of both looks on a rectangle
  // without width and on one without height, with no flags and activated.
  // Success criteria: Nothing is recorded, except by the methods that
  // Haiku draws without checking the rectangle: in the Haiku look the
  // scroll view frame, the arrow, the borders, the group frame, the frame
  // of a tab view's pages and the stepper button; in the BeOS look the
  // scroll view frame, the tabs and the scroll bar button.
  // Why it matters: Views shrink to nothing while a window is resized; the
  // ported methods check the rectangle first (BControlLook's
  // _ShouldDraw()), so that an empty control leaves no stray pixels.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const std::vector<std::string> haiku_draws = {
      "draw_scroll_view_frame",
      "draw_scroll_view_frame none",
      "draw_scroll_view_frame with both bars",
      "draw_scroll_view_frame plain with a bar",
      "draw_scroll_view_frame none with both bars",
      "draw_arrow_shape",
      "draw_border fancy",
      "draw_border plain",
      "draw_raised_border",
      "draw_group_frame",
      "draw_tab_content_frame",
      "draw_stepper_button"};
  const std::vector<std::string> be_draws = {
      "draw_scroll_view_frame",
      "draw_scroll_view_frame none",
      "draw_scroll_view_frame with both bars",
      "draw_scroll_view_frame plain with a bar",
      "draw_scroll_view_frame none with both bars",
      "draw_tab_frame",
      "draw_tabs on every side",
      "draw_scroll_bar_button"};

  for (const auto& look : ported_looks()) {
    const std::vector<std::string>& draws =
        look->info().id == "haiku" ? haiku_draws : be_draws;
    for (const look::ControlStateFlags flags :
         {look::ControlStateFlags{},
          look::ControlStateFlags(look::ControlState::activated)}) {
      for (const Call& call :
           calls_with(*look, look::all_borders, layout::Orientation::horizontal,
                      flags, panel)) {
        for (const gfx::Rect& start :
             {gfx::Rect{10, 10, 10, 40}, gfx::Rect{10, 10, 60, 10}}) {
          // When
          Drawing drawing;
          gfx::Rect rect = start;
          call.draw(drawing.context(), rect);
          const gfx::DisplayListRef list = drawing.finish();

          // Then
          const bool expected =
              std::ranges::find(draws, call.name) != draws.end();
          EXPECT_EQ(list->op_count() > 0, expected)
              << look->info().id << " " << call.name << " " << list->op_count();
        }
      }
    }
  }
}

TEST(PortedLookPathsTest, ALongScrollBarThumbHasThreeKnobDots) {
  // What is tested: draw_scroll_bar_thumb() with KnobStyle::dots on a long
  // and a short thumb, vertical and horizontal, in both looks.
  // Success criteria: The long thumb (140 pixels) records exactly two knob
  // dots more than the short one (30 pixels): Haiku draws a dot as two
  // squares, BeOS as one set of lines.
  // Why it matters: As in Haiku, a thumb shows one grip dot when it is short
  // and three when there is room; otherwise dots would spill over its ends.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const auto ops_of = [&](const look::ControlLook& look, gfx::Rect rect,
                          layout::Orientation orientation) {
    Drawing drawing;
    look.draw_scroll_bar_thumb(drawing.context(), rect, panel, {}, orientation,
                               look::KnobStyle::dots);
    return drawing.finish()->op_count();
  };

  for (const auto& look : ported_looks()) {
    const std::size_t ops_per_dot = look->info().id == "haiku" ? 2 : 1;
    // When
    const std::size_t long_vertical =
        ops_of(*look, {10, 10, 24, 150}, layout::Orientation::vertical);
    const std::size_t short_vertical =
        ops_of(*look, {10, 10, 24, 40}, layout::Orientation::vertical);
    const std::size_t long_horizontal =
        ops_of(*look, {10, 10, 150, 24}, layout::Orientation::horizontal);
    const std::size_t short_horizontal =
        ops_of(*look, {10, 10, 40, 24}, layout::Orientation::horizontal);

    // Then
    EXPECT_EQ(long_vertical, short_vertical + (2 * ops_per_dot))
        << look->info().id;
    EXPECT_EQ(long_horizontal, short_horizontal + (2 * ops_per_dot))
        << look->info().id;
  }
}

TEST(PortedLookPathsTest, ASplitterBeyondTheWholeNumbersOfAFloatEnds) {
  // What is tested: draw_splitter() of the Haiku, BeOS and flat looks,
  // horizontal and vertical, with a rectangle that reaches past 2^24, from
  // where a float has no next whole number.
  // Success criteria: Each call returns, and has recorded no more than the
  // few dots up to 2^24 and the background.
  // Why it matters: The looks place the dots by adding 1 to a float position.
  // Where that leaves the position as it is, the loop did not end, and
  // recorded dots until the memory was used up.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const float limit = 16777216.0F;
  for (const auto& look : {look::create_haiku_look(), look::create_be_look(),
                           look::create_flat_look()}) {
    // When
    Drawing down;
    gfx::Rect tall{10, limit - 4, 14, limit + 4};
    look->draw_splitter(down.context(), tall, panel,
                        layout::Orientation::horizontal, {}, {});
    Drawing across;
    gfx::Rect wide{limit - 4, 10, limit + 4, 14};
    look->draw_splitter(across.context(), wide, panel,
                        layout::Orientation::vertical, {}, {});

    // Then
    EXPECT_LT(down.finish()->op_count(), 40U) << look->info().id;
    EXPECT_LT(across.finish()->op_count(), 40U) << look->info().id;
  }
}

TEST(PortedLookPathsTest, HashMarksAppearOnlyWhereAsked) {
  // What is tested: draw_slider_hash_marks() with five marks at no side, at
  // the top or left, at the bottom or right and at both, in both
  // orientations and both looks.
  // Success criteria: No line without a side, ten lines (five marks of a
  // dark and a light line) on one side, twenty on both.
  // Why it matters: A slider's hash mark setting (BSlider::SetHashMarks())
  // decides on which sides marks are drawn.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);

  for (const auto& look : ported_looks()) {
    for (const layout::Orientation orientation :
         {layout::Orientation::horizontal, layout::Orientation::vertical}) {
      for (const auto& [location, lines] :
           std::to_array<std::pair<HashMarkLocation, std::size_t>>(
               {{HashMarkLocation::none, 0},
                {HashMarkLocation::top_or_left, 10},
                {HashMarkLocation::bottom_or_right, 10},
                {HashMarkLocation::both, 20}})) {
        // When
        Drawing drawing;
        gfx::Rect rect{10, 10, 110, 50};
        look->draw_slider_hash_marks(drawing.context(), rect, panel, 5,
                                     location, {}, orientation);
        const std::string dump = gfx::dump_text(*drawing.finish());

        // Then
        EXPECT_EQ(count(dump, " line="), lines)
            << look->info().id << " " << static_cast<int>(location);
      }
    }
  }
}

TEST(PortedLookPathsTest, AClickedCheckBoxShowsItsMarkHalfway) {
  // What is tested: draw_check_box() of the Haiku look while clicked, while
  // clicked and activated, and activated.
  // Success criteria: All three draw the mark; its color lies between the
  // panel and the mark color: closest to the panel while being clicked on,
  // closer to the mark while being clicked off, the mark color when
  // activated (Haiku's mix of 0.3, 0.7 and 1).
  // Why it matters: The mark fades in and out while the mouse is down,
  // showing what releasing the button will do.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const auto look = look::create_haiku_look();
  const auto mark_blue = [&](look::ControlStateFlags flags) {
    Drawing drawing;
    gfx::Rect rect{10, 10, 24, 24};
    look->draw_check_box(drawing.context(), rect, panel, flags);
    const std::string dump = gfx::dump_text(*drawing.finish());
    // the mark is the line of width 2; its color follows the colon
    const std::size_t mark = dump.find("DrawLines width=2");
    if (mark == std::string::npos) {
      return -1.0F;
    }
    return numbers_after(dump.substr(mark), ":(").at(2);
  };

  // When
  const float clicked = mark_blue(look::ControlState::clicked);
  const float clicked_off =
      mark_blue(look::ControlState::clicked | look::ControlState::activated);
  const float activated = mark_blue(look::ControlState::activated);

  // Then
  EXPECT_GT(activated, 0.0F);
  EXPECT_LT(activated, clicked_off);
  EXPECT_LT(clicked_off, clicked);
  EXPECT_LT(clicked, panel.b);
}

TEST(PortedLookPathsTest, ABlendedFrameIsTranslucent) {
  // What is tested: draw_button_frame() of the Haiku look with and without
  // ControlState::blend_frame, enabled, disabled and as the default button.
  // Success criteria: Without the flag every line is opaque; with it the
  // outer edge lines are translucent (alpha below 0.5).
  // Why it matters: A control on a parent that draws its children's
  // background (a desktop, an image) blends its frame instead of painting
  // the panel color around it (Haiku's B_BLEND_FRAME).
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const auto look = look::create_haiku_look();
  const auto lowest_alpha = [&](look::ControlStateFlags flags) {
    Drawing drawing;
    gfx::Rect rect{10, 10, 110, 34};
    look->draw_button_frame(drawing.context(), rect, panel, panel, flags);
    const std::string dump = gfx::dump_text(*drawing.finish());
    float lowest = 1;
    for (std::size_t at = dump.find(":("); at != std::string::npos;
         at = dump.find(":(", at + 2)) {
      lowest = std::min(lowest, numbers_after(dump.substr(at), ":(").at(3));
    }
    return lowest;
  };

  for (const look::ControlStateFlags flags :
       {look::ControlStateFlags{},
        look::ControlStateFlags(look::ControlState::disabled),
        look::ControlStateFlags(look::ControlState::default_button)}) {
    // When
    const float opaque = lowest_alpha(flags);
    const float blended = lowest_alpha(flags | look::ControlState::blend_frame);

    // Then
    EXPECT_EQ(opaque, 1.0F) << flags.raw();
    EXPECT_LT(blended, 0.5F) << flags.raw();
  }
}

TEST(PortedLookPathsTest, AnIconSitsBeforeTheLabelCenteredWithIt) {
  // What is tested: draw_label() with an icon of the Haiku and the BeOS
  // look: a label with an icon taller than the text, one with an icon
  // smaller than the text, an icon without a label, and neither.
  // Success criteria: With a label, the icon is drawn left of the text and
  // both are centered on each other within a pixel; an icon alone is drawn
  // without text; with neither nothing is drawn.
  // Why it matters: Buttons and menu items with icons (BButton::SetIcon())
  // line their icon up with the label.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const gfx::Bitmap tall({0, 0, 20, 20}, gfx::ColorSpace::rgba32);
  const gfx::Bitmap small({0, 0, 4, 4}, gfx::ColorSpace::rgba32);
  const layout::Alignment left{.horizontal = layout::HorizontalAlignment::left,
                               .vertical = layout::VerticalAlignment::middle};

  for (const auto& look : ported_looks()) {
    for (const gfx::Bitmap* icon : {&tall, &small}) {
      // When
      Drawing drawing;
      look->draw_label(drawing.context(), "OK", icon->image(),
                       {10, 10, 110, 50}, panel, {}, left);
      const std::string dump = gfx::dump_text(*drawing.finish());

      // Then
      ASSERT_EQ(count(dump, "DrawImage"), 1U) << dump;
      ASSERT_EQ(count(dump, "DrawGlyphRun"), 1U) << dump;
      const std::vector<float> image = numbers_after(dump, "dst=[");
      const std::vector<float> origin = numbers_after(dump, "origin=(");
      EXPECT_LE(image.at(2), origin.at(0)) << dump;
      // the fixed metrics: ascent 9, descent 3, so the text's middle is 3
      // above its baseline
      const float icon_middle = (image.at(1) + image.at(3)) / 2;
      EXPECT_NEAR(icon_middle, origin.at(1) - 3, 1.0F)
          << look->info().id << "\n"
          << dump;
    }

    // When
    Drawing icon_only;
    look->draw_label(icon_only.context(), "", tall.image(), {10, 10, 110, 50},
                     panel, {}, left);
    const std::string icon_dump = gfx::dump_text(*icon_only.finish());
    Drawing neither;
    look->draw_label(neither.context(), "", 0, {10, 10, 110, 50}, panel, {},
                     left);

    // Then
    EXPECT_EQ(count(icon_dump, "DrawImage"), 1U) << icon_dump;
    EXPECT_EQ(count(icon_dump, "DrawGlyphRun"), 0U) << icon_dump;
    EXPECT_EQ(neither.finish()->op_count(), 0U) << look->info().id;
  }
}

TEST(PortedLookPathsTest, LargerFontsWidenHaikusPopUpIndicator) {
  // What is tested: draw_menu_field_background() of the Haiku look with a
  // pop-up indicator at font size 12 and 24.
  // Success criteria: At size 24 the rectangle left for the label ends
  // further left than at size 12.
  // Why it matters: The indicator is as wide as the item spacing, which
  // grows with the font (BControlLook::ComposeSpacing()); the label must not
  // run under the arrow.
  //
  // Given
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const auto look = look::create_haiku_look();
  const auto label_end = [&](float size) {
    const SizedText text(size);
    Drawing drawing(text);
    gfx::Rect rect{10, 10, 150, 50};
    look->draw_menu_field_background(drawing.context(), rect, panel, true, {});
    return rect.x1;
  };

  // When
  const float normal = label_end(12.0F);
  const float larger = label_end(24.0F);

  // Then
  EXPECT_LT(larger, normal);
}

}  // namespace
