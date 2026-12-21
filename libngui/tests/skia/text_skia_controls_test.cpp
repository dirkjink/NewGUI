/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The controls with the bundled fonts, drawn by the Skia backend:
// buttons, choices, sliders, status bars, separators, spinners,
// switches, control icons, color controls, channel sliders and
// picture buttons, against their snapshots.
//
// The tests keep the suite TextSkiaTest of text_skia_test.cpp: their
// snapshots in libngui/tests/snapshots/ carry it in their names.

#include "rendered.hpp"
#include "skia/record_tree.hpp"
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

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;
using namespace std::chrono_literals;

// A button of 100 × 24 in the current look labeled "Click me", drawn as
// Haiku's BButton::draw(): frame, background, then the label centered in
// the whole button in the control text color.
DisplayListRef labeled_button(const text::TextSystem& text,
                              look::ControlStateFlags flags) {
  const auto look = look::LookRegistry::default_look();
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, 100, 24});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  const look::Palette& palette = scheme_palette();
  const Color base = palette.get(look::ColorRole::control_background);
  const Color background = palette.get(look::ColorRole::panel_background);
  const Color text_color = palette.get(look::ColorRole::control_text);
  gfx::Rect rect{0, 0, 100, 24};
  look->draw_button_frame(context, rect, base, background, flags);
  look->draw_button_background(context, rect, base, flags);
  look->draw_label(
      context, "Click me", 0, rect, base, flags,
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle},
      &text_color);
  return canvas.finish();
}

TEST(TextSkiaTest, ButtonLabelsMatchTheirSnapshots) {
  // What is tested: A button labeled "Click me" in the bundled plain
  // font, released and pressed, rendered by Skia at scale 1 and 2 against
  // the snapshots TextSkiaTest_LabeledButton*.<look>.<scheme>.skia.{1,2}x.png.
  // Success criteria: Within the text tolerance of specification 21.2
  // (at most 3 % differing pixels); the label is centered as Haiku's
  // DrawLabel() does it.
  // Why it matters: This is the first control with text: look, text
  // subsystem, BFont port, glyph runs and Skia's typefaces together. The
  // snapshots pin it down (there are no references from Haiku, 21.3).
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());

    for (const bool pressed : {false, true}) {
      const DisplayListRef list = labeled_button(
          *text, pressed
                     ? look::ControlStateFlags(look::ControlState::activated)
                     : look::ControlStateFlags());
      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, pressed ? "LabeledButtonPressed" : "LabeledButton",
            variant_options(variant, scale, Tolerance::text()));
      }
    }
  }
}

// A Button "Cancel" of 100 × 30 in \a state drawn by itself (draw()), as
// in a window, with the bundled font.
DisplayListRef button_in(const text::TextSystem& text, const char* state) {
  widgets::Button button({0, 0, 100, 30}, "button", "Cancel", nullptr);
  if (std::string_view(state) == "Default") {
    button.make_default(true);
  } else if (std::string_view(state) == "Disabled") {
    button.set_enabled(false);
  } else if (std::string_view(state) == "Pressed") {
    button.set_value(widgets::control_on);
  }
  button.resize_to(100, 30);
  button.move_to({0, 0});
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, 100, 30});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  button.draw(context);
  return canvas.finish();
}

TEST(TextSkiaTest, ButtonStatesMatchTheirSnapshots) {
  // What is tested: Button::draw() of a button "Cancel" of 100 × 30 as
  // an ordinary, a default, a disabled and a pressed button, rendered by
  // Skia at scale 1 and 2 against
  // TextSkiaTest_Button<State>.<look>.<scheme>.skia.*. Success criteria: Within
  // the text tolerance of 21.2: the look's frame (with the default button's
  // extra ring), the background darkened when pressed, the label centered, in
  // the disabled color when disabled. Why it matters: The first real control:
  // its flags (ControlLook:: flags()) and drawing calls must give the look's
  // pictures in every state (21.3: all states at scale 1 and 2).
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());

    for (const char* state : {"Normal", "Default", "Disabled", "Pressed"}) {
      const DisplayListRef list = button_in(*text, state);
      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("Button") + state,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
  }
}

// A check box or radio button of 120 × 24 labeled "Option" in \a state.
DisplayListRef choice_in(const text::TextSystem& text, std::string_view kind,
                         std::string_view state) {
  std::unique_ptr<widgets::Control> control;
  if (kind == "CheckBox") {
    control = std::make_unique<widgets::CheckBox>(gfx::Rect{0, 0, 120, 24}, "c",
                                                  "Option", nullptr);
  } else {
    control = std::make_unique<widgets::RadioButton>(gfx::Rect{0, 0, 120, 24},
                                                     "r", "Option", nullptr);
  }
  if (state == "On") {
    control->set_value(widgets::control_on);
  } else if (state == "Partial") {
    control->set_value(widgets::control_partially_on);
  } else if (state == "Disabled") {
    control->set_enabled(false);
  }
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, 120, 24});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  control->draw(context);
  return canvas.finish();
}

TEST(TextSkiaTest, ChoiceStatesMatchTheirSnapshots) {
  // What is tested: CheckBox::draw() off, on, partially on and disabled,
  // and RadioButton::draw() off and on, labeled "Option", 120 × 24, with
  // the bundled font as the default text system; rendered by Skia at
  // scale 1 and 2 against TextSkiaTest_<Kind><State>.<look>.<scheme>.skia.*.
  // Success criteria: Within the text tolerance of 21.2: the look's box or
  // knob 13 px from the top left at (0, 2), its mark for on and partially
  // on, the label left aligned after the label spacing, in the disabled
  // color when disabled.
  // Why it matters: The look's check box and radio button pictures in
  // every state (21.3), placed by the controls as in Haiku.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    auto cases = std::to_array<const std::pair<const char*, const char*>>(
        {{"CheckBox", "Off"},
         {"CheckBox", "On"},
         {"CheckBox", "Partial"},
         {"CheckBox", "Disabled"},
         {"RadioButton", "Off"},
         {"RadioButton", "On"}});
    for (const auto& [kind, state] : cases) {
      const DisplayListRef list = choice_in(*text, kind, state);
      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string(kind) + state,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

// A slider in \a kind ("Horizontal", "Triangle", "Vertical"), at its
// preferred size along the cross axis, drawn by itself.
DisplayListRef slider_in(const text::TextSystem& text, std::string_view kind,
                         gfx::Size& size) {
  std::unique_ptr<widgets::Slider> slider;
  if (kind == "Vertical") {
    slider = std::make_unique<widgets::Slider>("s", "Vol", nullptr, 0, 100,
                                               layout::Orientation::vertical);
    slider->set_value(25);
    size = {slider->preferred_size().w, 120};
  } else if (kind == "Triangle") {
    slider = std::make_unique<widgets::Slider>("s", "Balance", nullptr, 0, 100,
                                               layout::Orientation::horizontal,
                                               widgets::ThumbStyle::triangle);
    const gfx::Color fill =
        scheme_palette().get(look::ColorRole::keyboard_navigation);
    slider->use_fill_color(true, &fill);
    slider->set_value(70);
    size = {200, slider->preferred_size().h};
  } else {
    slider = std::make_unique<widgets::Slider>("s", "Volume", nullptr, 0, 100,
                                               layout::Orientation::horizontal);
    slider->set_limit_labels("Low", "High");
    slider->set_hash_marks(HashMarkLocation::both);
    slider->set_hash_mark_count(5);
    slider->set_value(30);
    size = {200, slider->preferred_size().h};
  }
  slider->resize_to(size.w, size.h);
  slider->set_value(slider->value() + 1);
  slider->set_value(slider->value() - 1);
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, size.w, size.h});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  slider->draw(context);
  return canvas.finish();
}

TEST(TextSkiaTest, SlidersMatchTheirSnapshots) {
  // What is tested: Slider::draw() of a horizontal slider with label,
  // limit labels and hash marks on both sides at 30; of a triangle thumb
  // with a fill color at 70; of a vertical slider at 25; with the bundled
  // font as the default text system, rendered by Skia at scale 1 and 2
  // against TextSkiaTest_Slider<Kind>.<look>.<scheme>.skia.*.
  // Success criteria: Within the text tolerance of 21.2: the look's bar
  // filled up to the thumb, the thumb at the value, hash marks, labels
  // where Haiku draws them.
  // Why it matters: The slider combines most of the look's slider methods
  // with its own geometry; both must match (21.3).
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    for (const char* kind : {"Horizontal", "Triangle", "Vertical"}) {
      gfx::Size size{};
      const DisplayListRef list = slider_in(*text, kind, size);
      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("Slider") + kind,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, StatusBarsMatchTheirSnapshots) {
  // What is tested: StatusBar::draw() at 30 of 100 with label, text,
  // trailing text and trailing label, 200 wide ("StatusBar") and 120 wide
  // so that the texts are shortened ("StatusBarTruncated"); with the
  // bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the left text
  // and the right text above the look's bar, filled to 30 %; at 120 the
  // left text cut at its end, the right one whole.
  // Why it matters: The texts and the fill are where Haiku puts them.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    for (const float width : {200.0F, 120.0F}) {
      widgets::StatusBar bar("bar", "Copying: ", " of 10");
      bar.set_to(30, "file.txt", "3");
      const gfx::Size size{width, bar.preferred_size().h};
      bar.resize_to(size.w, size.h);
      const gfx::extension::Caps caps;
      Canvas canvas({0, 0, size.w, size.h});
      look::DrawContext context{.canvas = canvas,
                                .caps = caps,
                                .palette = scheme_palette(),
                                .text = *text,
                                .scale = 1};
      bar.draw(context);
      const DisplayListRef list = canvas.finish();
      const std::string name = width > 150 ? "StatusBar" : "StatusBarTruncated";

      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, name, variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, SeparatorsAndOptionPopUpsMatchTheirSnapshots) {
  // What is tested: A view of 260 × 110 on the panel background in a
  // window, in each look (be, haiku, flat), its separators as high or
  // wide as they prefer: a fancy separator "Options" across the top, a
  // plain one
  // without a label below it, a pop-up "Size:" with Small, Medium (chosen)
  // and Large, a plain separator "Left" aligned left and a vertical fancy
  // one "V"; recorded with its children ("SeparatorsAndOptions"), with the
  // bundled fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the lines in the
  // middle of their views as the look draws a top (or left) border, broken
  // where the bold label is (centered, or 5 pixels from the left); the
  // pop-up as a menu field showing Medium after its label; the vertical
  // label upright on its line.
  // Why it matters: Haiku's BSeparatorView and OptionPopUp, drawn by each
  // look.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    Window window({0, 0, 300, 150}, "separators");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 260, 110}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    // at \a frame, as high (horizontal) or wide (vertical) as it prefers
    const auto add = [&form](std::unique_ptr<View> view, gfx::Rect frame) {
      const gfx::Size preferred = view->preferred_size();
      const bool horizontal = frame.width() > frame.height();
      view->move_to({frame.x0, frame.y0});
      view->resize_to(horizontal ? frame.width() : preferred.w,
                      horizontal ? preferred.h : frame.height());
      return form.add_child(std::move(view));
    };
    (void)add(std::make_unique<widgets::Separator>("Options"), {10, 4, 250, 5});
    (void)add(
        std::make_unique<widgets::Separator>(layout::Orientation::horizontal),
        {10, 25, 210, 26});
    auto pop_up = std::make_unique<widgets::OptionPopUp>(
        gfx::Rect{10, 32, 200, 56}, "size", "Size:", nullptr);
    for (const auto& [name, value] :
         {std::pair{"Small", 1}, std::pair{"Medium", 2},
          std::pair{"Large", 3}}) {
      (void)pop_up->add_option(name, value);
    }
    pop_up->set_value(2);
    (void)form.add_child(std::move(pop_up));
    (void)add(
        std::make_unique<widgets::Separator>(
            "Left", layout::Orientation::horizontal, BorderStyle::plain,
            layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                              .vertical = layout::VerticalAlignment::middle}),
        {10, 64, 200, 65});
    (void)add(std::make_unique<widgets::Separator>(
                  "V", layout::Orientation::vertical),
              {215, 30, 245, 106});
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "SeparatorsAndOptions",
          variant_options(variant, scale, Tolerance::text()));
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SpinnersMatchTheirSnapshots) {
  // What is tested: A view of 260 × 155 on the panel background in a
  // window, in each look (be, haiku, flat), with spinners of 240 × 24:
  // "Count:" at 3 with plus and minus, "Vertical:" at 7 with up and down
  // arrows, "Horizontal:" at 2 with left and right arrows, "Disabled:"
  // disabled at 4, and a decimal spinner "Zoom:" at 1.5 in the "C" number
  // format ("Spinners"); recorded with their children, with the bundled
  // fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label left,
  // the number right-aligned in the look's text field frame, two square
  // buttons at the right edge with their signs or arrows; disabled, all
  // of it dimmed; "1.50" with two digits.
  // Why it matters: Haiku's BAbstractSpinner draws its frame, label and
  // buttons through the look.
  //
  // Given
  const test::ScopedEnvironment numbers("LC_ALL", "C");
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    Window window({0, 0, 300, 200}, "spinners");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 260, 155}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    const auto spinner = [&form](const char* label, float top,
                                 std::int32_t value,
                                 widgets::SpinnerButtonStyle style) {
      auto made = std::make_unique<widgets::Spinner>(
          gfx::Rect{10, top, 250, top + 24}, label, label, nullptr);
      made->set_range(0, 10);
      made->set_value(value);
      made->set_button_style(style);
      return dynamic_cast<widgets::Spinner*>(form.add_child(std::move(made)));
    };
    (void)spinner("Count:", 5, 3, widgets::SpinnerButtonStyle::plus_minus);
    (void)spinner("Vertical:", 35, 7,
                  widgets::SpinnerButtonStyle::vertical_arrows);
    (void)spinner("Horizontal:", 65, 2,
                  widgets::SpinnerButtonStyle::horizontal_arrows);
    spinner("Disabled:", 95, 4, widgets::SpinnerButtonStyle::plus_minus)
        ->set_enabled(false);
    auto zoom = std::make_unique<widgets::DecimalSpinner>(
        gfx::Rect{10, 125, 250, 149}, "Zoom:", "Zoom:", nullptr);
    zoom->set_value(1.5);
    (void)form.add_child(std::move(zoom));
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "Spinners",
          variant_options(variant, scale, Tolerance::text()));
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SwitchesMatchTheirSnapshots) {
  // What is tested: A view of 200 × 125 on the panel background in a
  //   window, in each look (be, haiku, flat), with switches of 180 × 24:
  //   "Wi-Fi" off, "Bluetooth" on, "Airplane mode" disabled and off,
  //   "Location" disabled and on ("Switches"); recorded with the bundled
  //   fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: each switch at
  //   the look's size (switch_size()) with its label after it; on, the
  //   knob is at the right on the filled track, off at the left; disabled,
  //   switch and label are dimmed.
  // Why it matters: Switch is NewGUI's own control (18.14), drawn by the
  //   shared draw_switch() from the slider of each look; no other test
  //   pins how it looks.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    Window window({0, 0, 240, 160}, "switches");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 200, 125}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    const auto add_switch = [&form](const char* label, float top,
                                    std::int32_t value, bool enabled) {
      auto made = std::make_unique<widgets::Switch>(
          gfx::Rect{10, top, 190, top + 24}, label, label, nullptr);
      made->set_value(value);
      made->set_enabled(enabled);
      (void)form.add_child(std::move(made));
    };
    add_switch("Wi-Fi", 5, widgets::control_off, true);
    add_switch("Bluetooth", 35, widgets::control_on, true);
    add_switch("Airplane mode", 65, widgets::control_off, false);
    add_switch("Location", 95, widgets::control_on, false);
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "Switches",
          variant_options(variant, scale, Tolerance::text()));
    }
  }
  text::TextSystem::set_default(nullptr);
}

// An rgba32 icon of \a size × \a size pixels: an orange disc with a soft
// edge on transparency.
std::unique_ptr<gfx::Bitmap> disc_icon(std::int32_t size = 16) {
  const auto extent = static_cast<float>(size);
  auto icon = std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, extent, extent},
                                            gfx::ColorSpace::rgba32);
  for (std::int32_t y = 0; y < size; y++) {
    for (std::int32_t x = 0; x < size; x++) {
      const float dx = static_cast<float>(x) + 0.5F - (extent / 2);
      const float dy = static_cast<float>(y) + 0.5F - (extent / 2);
      const float coverage = std::clamp(
          (extent / 2) - 0.5F - std::sqrt((dx * dx) + (dy * dy)), 0.0F, 1.0F);
      const std::int32_t offset = (y * icon->bytes_per_row()) + (x * 4);
      const std::span<std::uint8_t> pixel =
          icon->bits().subspan(static_cast<std::size_t>(offset), 4);
      pixel[0] = 30;
      pixel[1] = 140;
      pixel[2] = 240;
      pixel[3] = static_cast<std::uint8_t>(coverage * 255);
    }
  }
  return icon;
}

TEST(TextSkiaTest, ControlIconsMatchTheirSnapshots) {
  // What is tested: A view of 300 × 120 on the panel background in a
  // window, in each look (be, haiku, flat), with a 16 × 16 icon (an
  // orange disc) on: buttons "Play" (off), "Record" (a toggle button, on)
  // and "Stop" (disabled), a button with the icon alone, a check box
  // "Loop" and a disabled radio button "Shuffle" ("ControlIcons");
  // recorded with their children, with the bundled fonts, rendered by
  // Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the icon left of
  // each label as the look places it (Haiku's DrawLabel()): darker on the
  // pressed toggle button, pale where disabled.
  // Why it matters: Haiku's controls show icons through SetIcon(); its
  // derived bitmaps mark the state.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const std::unique_ptr<gfx::Bitmap> icon = disc_icon();

  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    Window window({0, 0, 320, 160}, "icons");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 300, 120}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    const auto add = [&form, &icon](std::unique_ptr<widgets::Control> control) {
      widgets::Control* added =
          dynamic_cast<widgets::Control*>(form.add_child(std::move(control)));
      EXPECT_TRUE(added->set_icon(icon.get()).has_value());
      return added;
    };
    (void)add(std::make_unique<widgets::Button>(gfx::Rect{5, 5, 95, 35}, "play",
                                                "Play", nullptr));
    auto* record =
        dynamic_cast<widgets::Button*>(add(std::make_unique<widgets::Button>(
            gfx::Rect{100, 5, 195, 35}, "record", "Record", nullptr)));
    record->set_behavior(widgets::Button::Behavior::toggle);
    record->set_value(widgets::control_on);
    add(std::make_unique<widgets::Button>(gfx::Rect{200, 5, 290, 35}, "stop",
                                          "Stop", nullptr))
        ->set_enabled(false);
    (void)add(std::make_unique<widgets::Button>(gfx::Rect{5, 45, 45, 75},
                                                "alone", "", nullptr));
    (void)add(std::make_unique<widgets::CheckBox>(gfx::Rect{60, 50, 160, 70},
                                                  "loop", "Loop", nullptr));
    add(std::make_unique<widgets::RadioButton>(gfx::Rect{170, 50, 290, 70},
                                               "shuffle", "Shuffle", nullptr))
        ->set_enabled(false);
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ControlIcons",
          variant_options(variant, scale, Tolerance::text()));
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SmallControlIconsMatchTheirSnapshot) {
  // What is tested: A view of 220 × 40 on the panel background in a
  // window, with an icon of 8 × 8 (an orange disc),
  // lower than the text, on a button "Play" and a check box "Loop"
  // ("SmallControlIcons"); recorded with their children, with the bundled
  // fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: each icon left of
  // its label and centered on the text's height, as the look places it
  // (Haiku's DrawLabel()).
  // Why it matters: ControlIconsMatchTheirSnapshots uses an icon higher
  // than the text; the BeOS look moves a lower one down by a branch of
  // its own.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    const std::unique_ptr<gfx::Bitmap> icon = disc_icon(8);
    Window window({0, 0, 240, 60}, "icons");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 220, 40}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    std::vector<std::unique_ptr<widgets::Control>> controls;
    controls.push_back(std::make_unique<widgets::Button>(
        gfx::Rect{5, 5, 95, 35}, "play", "Play", nullptr));
    controls.push_back(std::make_unique<widgets::CheckBox>(
        gfx::Rect{110, 10, 210, 30}, "loop", "Loop", nullptr));
    for (std::unique_ptr<widgets::Control>& control : controls) {
      auto* added =
          dynamic_cast<widgets::Control*>(form.add_child(std::move(control)));
      ASSERT_TRUE(added->set_icon(icon.get()).has_value());
    }
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "SmallControlIcons",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, ColorControlsMatchTheirSnapshots) {
  // What is tested: In each look (be, haiku, flat), on the panel
  // background in a window: a color control of 32 × 8 cells of 8 pixels
  // at (200, 100, 50) with the ramps ("ColorRamps"), the same disabled
  // ("ColorRampsDisabled"), and one in palette mode at index 35
  // ("ColorPalette"); recorded with their text fields, with the bundled
  // fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's text
  // field frame around four ramps (gray, then red, green and blue with
  // the other components of the value), a white and black ring on the
  // red, green and blue ramps where the value is, the three fields with
  // 200, 100 and 50 beside them; disabled, the ramps flat in the value's
  // color and the fields dimmed; the palette as Haiku's 256 cells with a
  // light frame around the chosen one.
  // Why it matters: Haiku's BColorControl draws all of this itself; only
  // the frame and the fields come from the look.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    for (const char* name :
         {"ColorRamps", "ColorRampsDisabled", "ColorPalette"}) {
      Window window({0, 0, 500, 200}, "colors");
      View& form = *window.add_child(
          std::make_unique<View>(gfx::Rect{0, 0, 400, 80}, "form",
                                 follow_left_top, ViewFlag::will_draw));
      form.set_view_color(
          scheme_palette().get(look::ColorRole::panel_background));
      auto* control = dynamic_cast<widgets::ColorControl*>(
          form.add_child(std::make_unique<widgets::ColorControl>(
              gfx::Point{5, 5}, widgets::ColorControlLayout::cells32x8, 8.0F,
              "color")));
      control->set_color(gfx::Color::from_rgba8(200, 100, 50));
      if (std::string_view(name) == "ColorRampsDisabled") {
        control->set_enabled(false);
      }
      if (std::string_view(name) == "ColorPalette") {
        control->set_palette_mode(true);
        control->set_color(widgets::SystemPalette::color_for_index(35));
      }
      form.layout(false);

      // When
      const gfx::Rect bounds = form.bounds();
      Canvas canvas({0, 0, bounds.width(), bounds.height()});
      canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                       gfx::Paint{.color = scheme_palette().get(
                                      look::ColorRole::panel_background)});
      canvas.draw_list(record_tree(form, *text), {0, 0});
      const DisplayListRef list = canvas.finish();

      // Then
      for (const float scale : {1.0F, 2.0F}) {
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, name, variant_options(variant, scale, Tolerance::text()));
      }
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ChannelSlidersMatchTheirSnapshots) {
  // What is tested: In each look (be, haiku, flat), on the panel
  // background in a window: horizontal sliders "Balance" of three
  // channels at 200 × 75 with the values 20, 50 and 80 and the limit
  // labels "L" and "R", beside vertical sliders "Volume" of four channels
  // at 80 × 210 at 0, 30, 60 and 100 with "min" and "max"
  // ("ChannelSliders"); with the bundled fonts, rendered by Skia at scale
  // 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label
  // centered on top, the look's slider bar per channel with the look's
  // thumb where its value is, the limit labels at the ends (below the
  // horizontal ones, above and below the vertical ones).
  // Why it matters: Haiku's BChannelSlider draws its channels through the
  // look's slider bar and thumb.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    Window window({0, 0, 400, 300}, "channels");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 310, 225}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    auto* balance = dynamic_cast<widgets::ChannelSlider*>(
        form.add_child(std::make_unique<widgets::ChannelSlider>(
            gfx::Rect{5, 5, 205, 80}, "balance", "Balance", nullptr, 3)));
    balance->set_limit_labels("L", "R");
    for (const auto& [channel, value] :
         {std::pair{0, 20}, std::pair{1, 50}, std::pair{2, 80}}) {
      (void)balance->set_value_for(channel, value);
    }
    auto* volume = dynamic_cast<widgets::ChannelSlider*>(
        form.add_child(std::make_unique<widgets::ChannelSlider>(
            gfx::Rect{220, 5, 300, 215}, "volume", "Volume", nullptr, 4)));
    volume->set_limit_labels("min", "max");
    for (const auto& [channel, value] : {std::pair{0, 0}, std::pair{1, 30},
                                         std::pair{2, 60}, std::pair{3, 100}}) {
      (void)volume->set_value_for(channel, value);
    }
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ChannelSliders",
          variant_options(variant, scale, Tolerance::text()));
    }
  }
  text::TextSystem::set_default(nullptr);
}

// A picture of 32 × 32 for the picture buttons: a rounded square in
// \a fill with a dot in \a dot.
gfx::Picture lamp_picture(gfx::Color fill, gfx::Color dot) {
  Canvas canvas({0, 0, 32, 32});
  canvas.fill_rrect({.rect = {1, 1, 31, 31}, .radii = Radii::uniform(6)},
                    gfx::Paint{.color = fill});
  canvas.fill_ellipse({10, 10, 22, 22}, gfx::Paint{.color = dot});
  return gfx::Picture(canvas.finish());
}

TEST(TextSkiaTest, PictureButtonsMatchTheirSnapshots) {
  // What is tested: On the panel background: picture buttons of 32 × 32
  // with vector pictures (a rounded square with a dot: gray and dark when
  // off, green and light when on, pale ones while disabled), side by
  // side: one-state off, one-state on, two-state on, disabled off,
  // disabled on; then one of a bitmap of 32 × 32 pixels (red to the
  // right, green downwards) ("PictureButtons"); rendered by Skia at scale
  // 1 and 2.
  // Success criteria: Within the default tolerance: each button shows the
  // picture of its state, the bitmap's one its pixels scaled with the
  // window.
  // Why it matters: Haiku's BPictureButton shows its pictures as they
  // were drawn; NewGUI's pictures are DisplayLists of vectors and
  // bitmaps.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    const gfx::Picture off =
        lamp_picture({0.55F, 0.55F, 0.55F, 1}, {0.2F, 0.2F, 0.2F, 1});
    const gfx::Picture on =
        lamp_picture({0.1F, 0.6F, 0.2F, 1}, {0.9F, 1, 0.6F, 1});
    const gfx::Picture disabled_off =
        lamp_picture({0.8F, 0.8F, 0.8F, 1}, {0.6F, 0.6F, 0.6F, 1});
    const gfx::Picture disabled_on =
        lamp_picture({0.6F, 0.8F, 0.65F, 1}, {0.85F, 0.95F, 0.8F, 1});
    gfx::Bitmap bitmap({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
    ASSERT_TRUE(bitmap.init_check().has_value());
    {
      // B_RGBA32: blue, green, red, alpha
      const std::span<std::uint8_t> bits = bitmap.bits();
      for (std::int32_t y = 0; y < 32; y++) {
        for (std::int32_t x = 0; x < 32; x++) {
          const std::int32_t offset = (y * bitmap.bytes_per_row()) + (x * 4);
          const std::span<std::uint8_t> pixel =
              bits.subspan(static_cast<std::size_t>(offset), 4);
          pixel[0] = 40;
          pixel[1] = static_cast<std::uint8_t>(y * 8);
          pixel[2] = static_cast<std::uint8_t>(x * 8);
          pixel[3] = 255;
        }
      }
    }
    const gfx::Picture image(bitmap);

    Window window({0, 0, 300, 100}, "pictures");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 250, 42}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
    const auto add = [&form](float x, const gfx::Picture& off_picture,
                             const gfx::Picture& on_picture,
                             widgets::PictureButtonBehavior behavior) {
      auto* button = dynamic_cast<widgets::PictureButton*>(
          form.add_child(std::make_unique<widgets::PictureButton>(
              gfx::Rect{x, 5, x + 32, 37}, "lamp", off_picture, on_picture,
              nullptr, behavior)));
      return button;
    };
    (void)add(5, off, on, widgets::PictureButtonBehavior::one_state);
    add(45, off, on, widgets::PictureButtonBehavior::one_state)
        ->set_value(widgets::control_on);
    add(85, off, on, widgets::PictureButtonBehavior::two_state)
        ->set_value(widgets::control_on);
    for (const auto& [x, value] : {std::pair{125.0F, widgets::control_off},
                                   std::pair{165.0F, widgets::control_on}}) {
      widgets::PictureButton* disabled =
          add(x, off, on, widgets::PictureButtonBehavior::two_state);
      disabled->set_disabled_off(disabled_off);
      disabled->set_disabled_on(disabled_on);
      disabled->set_value(value);
      disabled->set_enabled(false);
    }
    (void)add(210, image, image, widgets::PictureButtonBehavior::one_state);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      const auto rendered = render_to_image(backend, *list, scale);
      ASSERT_TRUE(rendered.has_value()) << rendered.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *rendered, "PictureButtons",
          variant_options(variant, scale, Tolerance::exact()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

}  // namespace
