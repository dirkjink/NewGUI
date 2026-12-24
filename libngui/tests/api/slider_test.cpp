/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Slider beyond the sizes and the horizontal block thumb of control_test:
// vertical sliders with their texts, the update text of a subclass, the
// triangle thumb, hash marks and the focus mark the look is asked to draw;
// keys, the mouse and positions at the edges; the setters; assistive
// technology.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// What the look below was asked to draw.
struct SliderSeen {
  gfx::Rect bar{};
  gfx::Color left_fill{};
  gfx::Color right_fill{};
  std::vector<gfx::Rect> hash_marks;
  std::vector<std::int32_t> hash_counts;
  std::vector<gfx::Rect> block_thumbs;
  std::vector<gfx::Rect> triangle_thumbs;
  std::vector<std::pair<std::string, gfx::Point>> labels;
};
SliderSeen& seen() {
  static SliderSeen value;
  return value;
}

// The stub look recording a slider's drawing into seen; its bar is the
// color of the background it lies on.
class SliderRecordingLook : public StubLook {
 public:
  using StubLook::draw_label;
  using StubLook::draw_slider_bar;
  using StubLook::draw_slider_triangle;

  look::LookInfo info() const override {
    return {.id = "slider recording",
            .display_name = "Slider recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  gfx::Color slider_bar_color(const look::Palette& /*palette*/,
                              const gfx::Color& base) const override {
    return base;
  }

  void draw_slider_bar(look::DrawContext& /*unused*/, gfx::Rect rect,
                       const gfx::Color& /*unused*/, gfx::Color left_fill_color,
                       gfx::Color right_fill_color, float /*unused*/,
                       look::ControlStateFlags /*unused*/,
                       layout::Orientation /*unused*/) const override {
    seen().bar = rect;
    seen().left_fill = left_fill_color;
    seen().right_fill = right_fill_color;
  }

  void draw_slider_hash_marks(look::DrawContext& /*unused*/, gfx::Rect& rect,
                              const gfx::Color& /*unused*/, std::int32_t count,
                              HashMarkLocation /*unused*/,
                              look::ControlStateFlags /*unused*/,
                              layout::Orientation /*unused*/) const override {
    seen().hash_marks.push_back(rect);
    seen().hash_counts.push_back(count);
  }

  void draw_slider_thumb(look::DrawContext& /*unused*/, gfx::Rect& rect,
                         const gfx::Color& /*unused*/,
                         look::ControlStateFlags /*unused*/,
                         layout::Orientation /*unused*/) const override {
    seen().block_thumbs.push_back(rect);
  }

  void draw_slider_triangle(look::DrawContext& /*unused*/, gfx::Rect& rect,
                            const gfx::Color& /*unused*/,
                            look::ControlStateFlags /*unused*/,
                            layout::Orientation /*unused*/) const override {
    seen().triangle_thumbs.push_back(rect);
  }

  void draw_label(look::DrawContext& /*unused*/, std::string_view label,
                  const gfx::Color& /*unused*/,
                  look::ControlStateFlags /*unused*/, const gfx::Point& where,
                  const gfx::Color* /*unused*/) const override {
    seen().labels.emplace_back(label, where);
  }
};

void register_look() {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("slider recording",
               [] { return std::make_shared<const SliderRecordingLook>(); })
          .has_value();
  (void)registered;
}

// \a view recorded anew with the fixed text system; what the look drew.
SliderSeen record(View& view, gfx::DisplayListRef* list = nullptr) {
  view.invalidate();
  seen() = {};
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  gfx::DisplayListRef recorded = view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
  if (list != nullptr) {
    *list = std::move(recorded);
  }
  return seen();
}

// The drawn label \a text, or a point far away.
gfx::Point label_at(const SliderSeen& drawn, std::string_view text) {
  for (const auto& [label, where] : drawn.labels) {
    if (label == text) {
      return where;
    }
  }
  return {-1000, -1000};
}

// A slider that shows its value in percent ("40%") and counts how often it
// invoked its message and its modification message.
class PercentSlider : public widgets::Slider {
 public:
  using Slider::Slider;

  [[nodiscard]] std::string update_text() const override {
    return std::to_string(value()) + "%";
  }

  std::expected<void, Error> invoke(const Message* message) override {
    if (message != nullptr && message == modification_message()) {
      modified_++;
    } else {
      invoked_++;
    }
    return {};
  }

  [[nodiscard]] int invoked() const { return invoked_; }
  [[nodiscard]] int modified() const { return modified_; }

 private:
  int invoked_ = 0;
  int modified_ = 0;
};

// The two end points of the first line in \a list, or an impossible line.
gfx::Rect first_line(const gfx::DisplayList& list) {
  static const std::regex line(
      R"(line=\(([-0-9.]+) ([-0-9.]+)\)->\(([-0-9.]+) ([-0-9.]+)\))");
  const std::string dump = gfx::dump_text(list);
  std::smatch match;
  if (!std::regex_search(dump, match, line)) {
    return {-1, -1, -1, -1};
  }
  return {std::stof(match[1].str()), std::stof(match[2].str()),
          std::stof(match[3].str()), std::stof(match[4].str())};
}

TEST(SliderTest, AVerticalSliderStacksItsTexts) {
  // What is tested: A vertical slider 60 × 200 "Vol" (0 to 100) whose
  //   subclass shows the value in percent, with the limit labels "Lo" and
  //   "Hi", at 40, hash marks on both sides (5), recorded with the block
  //   thumb and with the triangle thumb while focused; its sizes and the
  //   values at the ends of its bar.
  // Success criteria: With the fixed text system (lines of 9 + 3, leading
  //   1) the label and "Hi" are stacked at the top, centered, "Lo" and
  //   "40%" at the bottom; the bar leaves room for them: (26, 33) to (33,
  //   167). The block thumb is centered on the position (112.6), the
  //   triangle beside the bar; the focus mark of a triangle is a line 2
  //   left of it. The hash marks reach 6 beyond the bar on both sides. The
  //   minimum is as wide as the widest text ("100%", 28) and as high as the
  //   texts and 32; the bottom of the triangle's bar is the minimum, the
  //   top the maximum.
  // Why it matters: Haiku's vertical BSlider (mixers, the Sounds
  //   preferences) stacks label, limits and value above and below its bar.
  //
  // Given
  register_look();
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 300}, "sliders");
  ASSERT_TRUE(window.set_control_look("slider recording").has_value());
  auto* slider = dynamic_cast<PercentSlider*>(
      window.add_child(std::make_unique<PercentSlider>(
          gfx::Rect{0, 0, 60, 200}, "volume", "Vol", nullptr, 0, 100,
          layout::Orientation::vertical)));
  slider->set_limit_labels("Lo", "Hi");
  slider->resize_to(60, 200);
  slider->set_value(40);
  slider->set_hash_marks(HashMarkLocation::both);
  slider->set_hash_mark_count(5);

  // When
  const SliderSeen block = record(*slider);
  slider->set_style(widgets::ThumbStyle::triangle);
  slider->make_focus(true);
  gfx::DisplayListRef list;
  const SliderSeen triangle = record(*slider, &list);
  const gfx::Size min = slider->min_size();
  const gfx::Size preferred = slider->preferred_size();
  const gfx::Size max = slider->max_size();
  // the triangle's bar reaches a pixel further: 7 from the ends, not 8
  const std::int32_t bottom = slider->value_for_point({0, 166});
  const std::int32_t top = slider->value_for_point({0, 33});

  // Then
  EXPECT_EQ(block.bar, (gfx::Rect{26, 33, 33, 167}));
  EXPECT_EQ(label_at(block, "Vol"), (gfx::Point{19, 9}));
  EXPECT_EQ(label_at(block, "Hi"), (gfx::Point{22.5F, 22}));
  EXPECT_EQ(label_at(block, "Lo"), (gfx::Point{22.5F, 196}));
  EXPECT_EQ(label_at(block, "40%"), (gfx::Point{19, 183}));
  ASSERT_EQ(block.block_thumbs.size(), 1U);
  EXPECT_EQ(block.block_thumbs[0], (gfx::Rect{22, 104, 36, 122}));
  ASSERT_EQ(block.hash_marks.size(), 1U);
  EXPECT_EQ(block.hash_marks[0], (gfx::Rect{20, 33, 39, 167}));
  EXPECT_EQ(block.hash_counts[0], 5);
  ASSERT_EQ(triangle.triangle_thumbs.size(), 1U);
  EXPECT_EQ(triangle.triangle_thumbs[0], (gfx::Rect{29, 106, 38, 119}));
  const gfx::Rect mark = first_line(*list);
  EXPECT_EQ(mark.x0, 27.5F);
  EXPECT_EQ(mark.x1, 27.5F);
  EXPECT_EQ(min, (gfx::Size{29, 83}));
  EXPECT_EQ(preferred, (gfx::Size{29, 101}));
  EXPECT_EQ(max, (gfx::Size{29, layout::size_unlimited}));
  EXPECT_EQ(bottom, 0);
  EXPECT_EQ(top, 100);
  EXPECT_EQ(slider->hash_marks(), HashMarkLocation::both);
  EXPECT_EQ(slider->hash_mark_count(), 5);
  EXPECT_EQ(slider->style(), widgets::ThumbStyle::triangle);
}

TEST(SliderTest, AHorizontalSliderShowsItsUpdateTextOnTheRight) {
  // What is tested: A horizontal slider 200 × 60 "Volume" (0 to 100) that
  //   shows its value in percent, at 40, with only the limit label "Hi";
  //   its minimum size; recorded focused with the block thumb and with the
  //   triangle; a slider without label that shows its value.
  // Success criteria: "40%" ends at the right edge on the label's line;
  //   "Hi" ends at the right edge at the bottom. The minimum is as wide as
  //   label, two "M" and "100%" (42 + 14 + 28) and two rows of text high.
  //   The focus mark of a block thumb is a rectangle inside it, of a
  //   triangle a line 2 below it. Without a label the update text still
  //   moves the bar down by a row.
  // Why it matters: Haiku's BSlider draws the value text of subclasses
  //   such as the volume control's; its size must leave room for it.
  //
  // Given
  register_look();
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 300}, "sliders");
  ASSERT_TRUE(window.set_control_look("slider recording").has_value());
  auto* slider = dynamic_cast<PercentSlider*>(
      window.add_child(std::make_unique<PercentSlider>(
          gfx::Rect{0, 0, 200, 60}, "volume", "Volume", nullptr, 0, 100)));
  slider->set_limit_labels("", "Hi");
  slider->resize_to(200, 60);
  slider->set_value(40);
  auto* bare = dynamic_cast<PercentSlider*>(
      window.add_child(std::make_unique<PercentSlider>(
          gfx::Rect{0, 100, 200, 160}, "bare", "", nullptr, 0, 100)));
  bare->set_value(10);
  slider->make_focus(true);

  // When
  const gfx::Size min = slider->min_size();
  gfx::DisplayListRef block_list;
  const SliderSeen block = record(*slider, &block_list);
  slider->set_style(widgets::ThumbStyle::triangle);
  gfx::DisplayListRef triangle_list;
  const SliderSeen triangle = record(*slider, &triangle_list);
  const gfx::Rect bare_bar = bare->bar_frame();

  // Then
  EXPECT_EQ(label_at(block, "40%"), (gfx::Point{199 - 21, 9}));
  EXPECT_EQ(label_at(block, "Hi"), (gfx::Point{199 - 14, 59 - 3}));
  EXPECT_EQ(min, (gfx::Size{42 + 14 + 28 + 1, 12 + 6 + (2 * 16) + 1}));
  EXPECT_NE(gfx::dump_text(*block_list).find("StrokeRect"), std::string::npos);
  ASSERT_EQ(triangle.triangle_thumbs.size(), 1U);
  const gfx::Rect line = first_line(*triangle_list);
  EXPECT_EQ(line.y0, line.y1);
  EXPECT_EQ(line.y0, triangle.triangle_thumbs[0].y1 - 1 + 2 + 0.5F);
  EXPECT_EQ(bare_bar.y0, 6 + 12 + 4);
}

TEST(SliderTest, KeysMouseAndPositionsAtTheEdges) {
  // What is tested: A slider (0 to 100) 200 × 35 that counts its
  //   invocations, with a modification message: keys while disabled,
  //   hidden and empty; Home, End, "a"; key up after a change and again;
  //   set_position() -1, 2; a press outside the bar while disabled, then
  //   enabled, a move and a release; a move and a release without a press;
  //   a vertical slider dragged beyond both ends; set_range() 10 to 5 and
  //   20 to 30; equal limits.
  // Success criteria: Disabled, hidden or empty keys change nothing; Home
  //   goes to 0 and End to 100 with a modification each; other keys are
  //   Control's. Key up invokes once after a change. Positions beyond 0 and
  //   1 clip. A disabled press changes nothing; the press moves the value
  //   to the point with a modification, the release invokes; without a
  //   press move and release change nothing. Dragged beyond its ends the
  //   vertical slider stops at its limits. Reversed limits are ignored (and
  //   assert in a debug build, ADR-141), narrower ones clip the value; with
  //   equal limits the position is 0.
  // Why it matters: Haiku's BSlider tracks the mouse and the keys and
  //   tells its target while the value changes and when it is set.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  PercentSlider slider({0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100);
  slider.set_modification_message(
      std::make_unique<Message>(four_char_code("MODI")));
  PercentSlider upright({0, 0, 40, 200}, "upright", "", nullptr, 0, 100,
                        layout::Orientation::vertical);

  // When
  slider.set_enabled(false);
  slider.key_down(std::string(1, keys::end));
  slider.set_enabled(true);
  slider.hide();
  slider.key_down(std::string(1, keys::end));
  slider.show();
  slider.key_down("");
  const std::int32_t unchanged = slider.value();
  slider.key_down(std::string(1, keys::end));
  const std::int32_t end = slider.value();
  slider.key_up(std::string(1, keys::end));
  slider.key_up(std::string(1, keys::end));
  const int invoked_by_key = slider.invoked();
  slider.key_down(std::string(1, keys::home));
  const std::int32_t home = slider.value();
  slider.key_down("a");
  const int modified_by_keys = slider.modified();
  slider.set_position(-1);
  const std::int32_t below = slider.value();
  slider.set_position(2);
  const std::int32_t beyond = slider.value();
  slider.set_enabled(false);
  slider.mouse_down({55, 5});
  const std::int32_t disabled_press = slider.value();
  slider.set_enabled(true);
  slider.mouse_down({55, 5});
  const std::int32_t pressed = slider.value();
  slider.mouse_moved({99.5F, 5}, MouseTransit::inside, nullptr);
  const std::int32_t moved = slider.value();
  slider.mouse_up({99.5F, 5});
  const int invoked_by_mouse = slider.invoked() - invoked_by_key;
  slider.mouse_moved({190, 5}, MouseTransit::inside, nullptr);
  slider.mouse_up({190, 5});
  const std::int32_t untracked = slider.value();
  upright.mouse_down({20, 100});
  upright.mouse_moved({20, 500}, MouseTransit::outside, nullptr);
  const std::int32_t upright_bottom = upright.value();
  upright.mouse_moved({20, -300}, MouseTransit::outside, nullptr);
  const std::int32_t upright_top = upright.value();
  upright.mouse_up({20, -300});
#ifdef NDEBUG
  slider.set_range(10, 5);
#else
  EXPECT_DEATH(slider.set_range(10, 5), "minimum above the maximum");
#endif
  const std::int32_t min = slider.range().min;
  const std::int32_t max = slider.range().max;
  slider.set_value(25);
  slider.set_range(20, 30);
  const std::int32_t narrowed = slider.value();
  slider.set_range(30, 30);
  const float equal_position = slider.position();

  // Then
  EXPECT_EQ(unchanged, 0);
  EXPECT_EQ(end, 100);
  EXPECT_EQ(invoked_by_key, 1);
  EXPECT_EQ(home, 0);
  EXPECT_EQ(modified_by_keys, 2);
  EXPECT_EQ(below, 0);
  EXPECT_EQ(beyond, 100);
  EXPECT_EQ(disabled_press, 100);
  EXPECT_EQ(pressed, 25);
  EXPECT_EQ(moved, 50);
  EXPECT_EQ(invoked_by_mouse, 1);
  EXPECT_EQ(untracked, 50);
  EXPECT_EQ(upright_bottom, 0);
  EXPECT_EQ(upright_top, 100);
  EXPECT_EQ(min, 0);
  EXPECT_EQ(max, 100);
  EXPECT_EQ(narrowed, 25);
  EXPECT_EQ(slider.value(), 30);
  EXPECT_EQ(equal_position, 0);
}

TEST(SliderTest, SpaceAndEnterLeaveTheValue) {
  // What is tested: A slider (0 to 100) with a modification message moved
  //   to 100 by End (pressed and released), then Space pressed and
  //   released, then Enter pressed and released.
  // Success criteria: End sends the modification message and, released,
  //   the message, once each. Space and Enter leave the value at 100 and
  //   send nothing more.
  // Why it matters: Control::key_down() set the value to 0, then to 1, and
  //   sent the message on each press and again on each release: the
  //   user's setting was lost to the key that also confirms a dialog (API
  //   consistency analysis of 2026-12-16, finding 4). ChannelSlider and
  //   ColorControl already passed these keys by.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  PercentSlider slider({0, 0, 200, 35}, "slider", "", nullptr, 0, 100);
  slider.set_modification_message(
      std::make_unique<Message>(four_char_code("MODI")));
  slider.key_down(std::string(1, keys::end));
  slider.key_up(std::string(1, keys::end));

  // When
  slider.key_down(std::string(1, keys::space));
  slider.key_up(std::string(1, keys::space));
  const std::int32_t after_space = slider.value();
  slider.key_down(std::string(1, keys::enter));
  slider.key_up(std::string(1, keys::enter));

  // Then
  EXPECT_EQ(after_space, 100);
  EXPECT_EQ(slider.value(), 100);
  EXPECT_EQ(slider.invoked(), 1);
  EXPECT_EQ(slider.modified(), 1);
}

TEST(SliderTest, ADragStopsAtTheEndsOfTheBar) {
  // What is tested: A slider (0 to 100) 200 × 35 pressed in the middle,
  //   dragged far left, to where its thumb already is, far right, released;
  //   value_for_point() of a slider only 10 wide.
  // Success criteria: Dragged beyond the bar the value stops at 0 and 100,
  //   each change a modification; a move to the thumb's own place changes
  //   nothing; the release invokes once. A slider with no room for its bar
  //   gives its minimum for any point.
  // Why it matters: Haiku's BSlider keeps the thumb on the bar however far
  //   the mouse goes; NewGUI must not divide by a bar of no length.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  PercentSlider slider({0, 0, 200, 35}, "slider", "", nullptr, 0, 100);
  slider.set_modification_message(
      std::make_unique<Message>(four_char_code("MODI")));
  const PercentSlider narrow({0, 0, 10, 35}, "narrow", "", nullptr, -5, 5);

  // When
  slider.mouse_down({99.5F, 5});
  const std::int32_t pressed = slider.value();
  slider.mouse_moved({-50, 5}, MouseTransit::outside, nullptr);
  const std::int32_t far_left = slider.value();
  const int modified = slider.modified();
  slider.mouse_moved({slider.thumb_frame().x0 + 8, 5}, MouseTransit::inside,
                     nullptr);
  const int same_place = slider.modified() - modified;
  slider.mouse_moved({500, 5}, MouseTransit::outside, nullptr);
  const std::int32_t far_right = slider.value();
  slider.mouse_up({500, 5});
  const std::int32_t no_room = narrow.value_for_point({5, 5});

  // Then
  EXPECT_EQ(pressed, 50);
  EXPECT_EQ(far_left, 0);
  EXPECT_EQ(same_place, 0);
  EXPECT_EQ(far_right, 100);
  EXPECT_EQ(slider.modified(), 3);
  EXPECT_EQ(slider.invoked(), 1);
  EXPECT_EQ(no_room, -5);
}

TEST(SliderTest, TheConstructorsSwapReversedLimits) {
  // What is tested: Sliders made with the limits 100 and 0 by each of the
  //   three constructors (frame, frame and orientation, layout); the first,
  //   200 × 35, pressed in the middle of its bar and released.
  // Success criteria: Each slider has the limits 0 and 100 and the value
  //   0; the press gives 50.
  // Why it matters: The constructors stored reversed limits that
  //   set_range() refuses, and the mouse then called std::clamp() with
  //   its lower bound above the upper one (undefined behavior; API
  //   consistency analysis of 2026-12-16, finding 3).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  PercentSlider framed({0, 0, 200, 35}, "framed", "", nullptr, 100, 0);
  const PercentSlider upright({0, 0, 40, 200}, "upright", "", nullptr, 100, 0,
                              layout::Orientation::vertical);
  const widgets::Slider layouted("layouted", "", nullptr, 100, 0,
                                 layout::Orientation::horizontal);

  // When
  std::vector<std::int32_t> limits;
  for (const widgets::Slider* slider :
       {static_cast<const widgets::Slider*>(&framed),
        static_cast<const widgets::Slider*>(&upright), &layouted}) {
    const widgets::Range<std::int32_t> range = slider->range();
    limits.insert(limits.end(), {range.min, range.max, slider->value()});
  }
  framed.mouse_down({99.5F, 5});
  const std::int32_t pressed = framed.value();
  framed.mouse_up({99.5F, 5});

  // Then
  EXPECT_EQ(limits,
            (std::vector<std::int32_t>{0, 100, 0, 0, 100, 0, 0, 100, 0}));
  EXPECT_EQ(pressed, 50);
}

TEST(SliderTest, TheSettersKeepTheirLimits) {
  // What is tested: set_snooze_amount() 5, 2000000 and 50000;
  //   set_bar_thickness() 0.3, 4.6 and 5; use_fill_color() with a color,
  //   then without one, read with and without a pointer; the fill drawn;
  //   set_orientation() to the same; set_label(); the default bar after the
  //   application's colors change, and a bar set by the application;
  //   get_preferred_size() with nothing to fill and, upright, with both;
  //   resized to nothing; a
  //   layouted slider given limit labels.
  // Success criteria: The snooze time is clipped to 10 ms ... 1 s, the
  //   thickness to at least 1 and rounded. The fill color stays until
  //   replaced and the look draws the bar's left part in it. The default
  //   bar follows the new panel background, a set bar color stays. Upright,
  //   the 35 high slider prefers its preferred height (101). A layouted
  //   slider keeps its frame when it gets limit labels.
  // Why it matters: Haiku's BSlider setters; the application's colors may
  //   change while the slider is shown.
  //
  // Given
  register_look();
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const look::Palette saved = look::Palette::current();
  Window window({0, 0, 300, 300}, "sliders");
  ASSERT_TRUE(window.set_control_look("slider recording").has_value());
  auto* slider = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100)));
  auto* painted = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{0, 50, 200, 85}, "painted", "Paint", nullptr, 0, 100)));
  widgets::Slider layouted("layouted", "Layouted", nullptr, 0, 10,
                           layout::Orientation::horizontal);
  const gfx::Color red{1, 0, 0, 1};
  const gfx::Color blue{0, 0, 1, 1};

  // When
  std::vector<std::int32_t> snoozes;
  for (const std::int32_t snooze : {5, 2000000, 50000}) {
    slider->set_snooze_amount(snooze);
    snoozes.push_back(slider->snooze_amount());
  }
  std::vector<float> thicknesses;
  for (const float thickness : {0.3F, 4.6F, 5.0F}) {
    slider->set_bar_thickness(thickness);
    thicknesses.push_back(slider->bar_thickness());
  }
  slider->use_fill_color(true, &red);
  slider->use_fill_color(true, nullptr);
  gfx::Color fill{0, 0, 0, 0};
  const bool uses_fill = slider->fill_color(&fill);
  const bool uses_fill_unread = slider->fill_color(nullptr);
  const SliderSeen drawn = record(*slider);
  slider->set_orientation(layout::Orientation::horizontal);
  slider->set_label("Loudness");
  painted->set_bar_color(blue);
  look::Palette::set_current(look::Palette::dark());
  Message colors(msg_colors_updated);
  slider->message_received(&colors);
  painted->message_received(&colors);
  const gfx::Color followed = slider->bar_color();
  const gfx::Color kept = painted->bar_color();
  look::Palette::set_current(saved);
  slider->get_preferred_size(nullptr, nullptr);
  slider->set_orientation(layout::Orientation::vertical);
  slider->get_preferred_size(nullptr, nullptr);
  float width = 0;
  float height = 0;
  slider->get_preferred_size(&width, &height);
  slider->resize_to(0, 0);
  const gfx::Rect before = layouted.frame();
  layouted.set_limit_labels("Min", "Max");

  // Then
  EXPECT_EQ(snoozes, (std::vector<std::int32_t>{10000, 1000000, 50000}));
  EXPECT_EQ(thicknesses, (std::vector<float>{1, 5, 5}));
  EXPECT_TRUE(uses_fill);
  EXPECT_TRUE(uses_fill_unread);
  EXPECT_EQ(fill, red);
  EXPECT_EQ(drawn.left_fill, red);
  EXPECT_NE(drawn.right_fill, red);
  EXPECT_EQ(slider->label(), "Loudness");
  EXPECT_EQ(followed,
            look::Palette::dark().get(look::ColorRole::panel_background));
  EXPECT_EQ(kept, blue);
  EXPECT_EQ(height, 101);
  EXPECT_GT(width, 0);
  EXPECT_EQ(layouted.frame(), before);
  EXPECT_EQ(layouted.max_limit_label(), "Max");
}

TEST(SliderTest, HashMarksAreAtMostOnePerPixel) {
  // What is tested: A horizontal slider of 200 × 35 and a vertical one of
  //   35 × 200 with hash marks on both sides, given the largest int32 as
  //   their number, then 7, then -3; each recorded with a look that notes
  //   the number it is asked to draw.
  // Success criteria: hash_mark_count() gives what was set, and 0 for the
  //   negative number. The look is asked for no more marks than the bar is
  //   long in pixels (the width or the height of the hash marks'
  //   rectangle), for 7 when 7 are set and for none of a negative number.
  // Why it matters: The looks draw two lines for every mark; a number
  //   from a computation, such as one mark per unit of a wide range, kept
  //   the window's thread busy for minutes, ran out of memory or
  //   overflowed int32 in the looks.
  //
  // Given
  register_look();
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 300}, "sliders");
  ASSERT_TRUE(window.set_control_look("slider recording").has_value());
  auto* flat = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{0, 0, 200, 35}, "flat", "Flat", nullptr, 0, 100)));
  auto* upright = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{210, 0, 245, 200}, "upright", "Up", nullptr, 0, 100,
          layout::Orientation::vertical)));
  flat->set_hash_marks(HashMarkLocation::both);
  upright->set_hash_marks(HashMarkLocation::both);
  constexpr std::int32_t huge = std::numeric_limits<std::int32_t>::max();

  // When
  flat->set_hash_mark_count(huge);
  upright->set_hash_mark_count(huge);
  const std::int32_t kept = flat->hash_mark_count();
  const SliderSeen wide = record(*flat);
  const SliderSeen high = record(*upright);
  flat->set_hash_mark_count(7);
  const SliderSeen seven = record(*flat);
  flat->set_hash_mark_count(-3);
  const std::int32_t negative = flat->hash_mark_count();
  const SliderSeen none = record(*flat);

  // Then
  EXPECT_EQ(kept, huge);
  ASSERT_EQ(wide.hash_counts.size(), 1U);
  EXPECT_GT(wide.hash_counts[0], 100);
  EXPECT_LE(static_cast<float>(wide.hash_counts[0]),
            wide.hash_marks[0].width());
  ASSERT_EQ(high.hash_counts.size(), 1U);
  EXPECT_GT(high.hash_counts[0], 50);
  EXPECT_LE(static_cast<float>(high.hash_counts[0]),
            high.hash_marks[0].height());
  ASSERT_EQ(seven.hash_counts.size(), 1U);
  EXPECT_EQ(seven.hash_counts[0], 7);
  EXPECT_EQ(negative, 0);
  ASSERT_EQ(none.hash_counts.size(), 1U);
  EXPECT_EQ(none.hash_counts[0], 0);
}

TEST(SliderTest, NotANumberKeepsThePosition) {
  // What is tested: A slider from 0 to 100 at 40: set_position() with NaN,
  //   then with 0.25.
  // Success criteria: NaN changes nothing, the value stays 40; 0.25 is
  //   taken, the value is 25.
  // Why it matters: NaN, as 0 / 0 gives it, failed both comparisons with
  //   the ends, passed the clamp and was converted to int32, which is
  //   undefined behavior (ADR-138: NaN keeps the old value).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Slider slider({0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100);
  slider.set_value(40);

  // When
  slider.set_position(std::numeric_limits<float>::quiet_NaN());
  const std::int32_t after_nan = slider.value();
  slider.set_position(0.25F);

  // Then
  EXPECT_EQ(after_nan, 40);
  EXPECT_EQ(slider.value(), 25);
}

TEST(SliderTest, ABarThicknessThatIsNoFiniteNumberIsIgnored) {
  // What is tested: A slider with a bar 6 thick: set_bar_thickness() with
  //   NaN and with infinity, then with 8.
  // Success criteria: NaN and infinity change nothing, the thickness stays
  //   6; 8 is taken.
  // Why it matters: NaN passed the comparison with the minimum and was
  //   stored: the bar and the slider's size were computed from it
  //   (ADR-138: NaN keeps the old value).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Slider slider({0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100);
  slider.set_bar_thickness(6);

  // When
  slider.set_bar_thickness(std::numeric_limits<float>::quiet_NaN());
  const float nan_thick = slider.bar_thickness();
  slider.set_bar_thickness(std::numeric_limits<float>::infinity());
  const float infinitely_thick = slider.bar_thickness();
  slider.set_bar_thickness(8);

  // Then
  EXPECT_EQ(nan_thick, 6);
  EXPECT_EQ(infinitely_thick, 6);
  EXPECT_EQ(slider.bar_thickness(), 8);
}

TEST(SliderTest, ItsOwnLimitLabelsCanBeSwapped) {
  // What is tested: A slider with the limit labels "Low" and "High" given
  //   its own labels the other way round:
  //   set_limit_labels(max_limit_label(), min_limit_label()).
  // Success criteria: The labels are swapped: "High" at the minimum, "Low"
  //   at the maximum.
  // Why it matters: The arguments are views; the second one pointed into
  //   the label the first assignment had just replaced, so both labels
  //   became the same (or freed storage was read for longer labels).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Slider slider({0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100);
  slider.set_limit_labels("Low", "High");

  // When
  slider.set_limit_labels(slider.max_limit_label(), slider.min_limit_label());

  // Then
  EXPECT_EQ(slider.min_limit_label(), "High");
  EXPECT_EQ(slider.max_limit_label(), "Low");
}

TEST(SliderTest, AssistiveTechnologyStepsAndSetsIt) {
  // What is tested: The accessible info of a slider (0 to 100) that shows
  //   its value in percent, at 40; increment, set_value with 1e12, without
  //   a number, focus; disabled: its info and increment.
  // Success criteria: A slider with the value text "40%", number 40 between
  //   0 and 100, with increment, decrement and set_value. Increment steps
  //   by the key increment (41); 1e12 is clipped to 100 and invoked;
  //   without a number it is invalid_argument; focus is left to View, which
  //   takes it. Disabled it
  //   offers no steps and refuses them (not_supported).
  // Why it matters: Screen readers read and set sliders as their keys do.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  PercentSlider slider({0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100);
  slider.set_value(40);
  using accessibility::AccessibleAction;

  // When
  accessibility::AccessibleInfo info;
  slider.get_accessible_info(&info);
  slider.get_accessible_info(nullptr);
  const auto up =
      slider.perform_accessible_action(AccessibleAction::increment, Message());
  const std::int32_t stepped = slider.value();
  Message huge;
  (void)huge.add_double("number", 1e12);
  const auto set =
      slider.perform_accessible_action(AccessibleAction::set_value, huge);
  const std::int32_t clipped = slider.value();
  const int invoked = slider.invoked();
  const auto no_number =
      slider.perform_accessible_action(AccessibleAction::set_value, Message());
  const auto focus =
      slider.perform_accessible_action(AccessibleAction::focus, Message());
  slider.set_enabled(false);
  accessibility::AccessibleInfo disabled;
  slider.get_accessible_info(&disabled);
  const auto refused =
      slider.perform_accessible_action(AccessibleAction::increment, Message());

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::slider);
  EXPECT_EQ(info.value, "40%");
  EXPECT_EQ(info.numeric_value, 40);
  EXPECT_EQ(info.minimum, 0);
  EXPECT_EQ(info.maximum, 100);
  EXPECT_TRUE(info.actions.has(AccessibleAction::increment));
  EXPECT_TRUE(info.actions.has(AccessibleAction::set_value));
  EXPECT_FALSE(info.actions.has(AccessibleAction::click));
  EXPECT_TRUE(up.has_value());
  EXPECT_EQ(stepped, 41);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(clipped, 100);
  EXPECT_EQ(invoked, 1);
  EXPECT_EQ(no_number.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(focus.has_value());
  EXPECT_FALSE(disabled.actions.has(AccessibleAction::increment));
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
}

TEST(SliderTest, OnlyAKeyThatMovedTheValueSendsTheMessageWhenReleased) {
  // What is tested: A slider (0 to 100): Tab released on it untouched; the
  //   program sets 40, then Tab released; a press beside the bar that moves
  //   the value, released, then Tab released; End held (two presses) and
  //   released.
  // Success criteria: Nothing is sent for the Tabs, one message for the
  //   mouse, one for End.
  // Why it matters: Tab that brings the focus is released on the slider. The
  //   release compared the thumb with its place at the last key, so it sent
  //   the message for a value the program had set (ADR-140; defect analysis
  //   2026-12-23T20-33-14, finding 5).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  PercentSlider slider({0, 0, 200, 35}, "slider", "", nullptr, 0, 100);
  const std::string tab(1, keys::tab);
  const std::string end(1, keys::end);

  // When
  slider.key_up(tab);
  const int untouched = slider.invoked();
  slider.set_value(40);
  slider.key_up(tab);
  const int set_by_program = slider.invoked();
  slider.mouse_down({150, 2});
  slider.mouse_up({150, 2});
  const std::int32_t pressed = slider.value();
  const int by_mouse = slider.invoked();
  slider.key_up(tab);
  const int after_mouse = slider.invoked();
  slider.key_down(end);
  slider.key_down(end);
  slider.key_up(end);
  slider.key_up(tab);

  // Then
  EXPECT_EQ(untouched, 0);
  EXPECT_EQ(set_by_program, 0);
  EXPECT_NE(pressed, 40);
  EXPECT_EQ(by_mouse, 1);
  EXPECT_EQ(after_mouse, 1);
  EXPECT_EQ(slider.invoked(), 2);
}

}  // namespace
