/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/look/control_look.hpp>

#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::test {

// A look that draws nothing and records which methods were called, in
// order. Every draw_…_frame() method shrinks the rectangle by 1 on each side
// (L6). For tests of the ControlLook interface, of controls and of the look
// registry. All overrides; generated from look::ControlLook, so that the
// stub breaks the build when the interface changes.
class StubLook : public look::ControlLook {
 public:
  std::vector<std::string> calls() const {
    const std::scoped_lock lock(lock_);
    return calls_;
  }

  look::LookInfo info() const override {
    return {.id = "stub",
            .display_name = "Stub",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  layout::Alignment default_label_alignment() const override {
    return {.horizontal = layout::HorizontalAlignment::left,
            .vertical = layout::VerticalAlignment::middle};
  }

  float default_label_spacing(const text::TextSystem& /*text*/) const override {
    return 5;
  }

  float default_item_spacing(const text::TextSystem& /*text*/) const override {
    return 5;
  }

  void draw_button_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                         const gfx::Color& /*base*/,
                         const gfx::Color& /*background*/,
                         look::ControlStateFlags /*flags*/,
                         look::BorderFlags /*borders*/) const override {
    record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                         float /*radius*/, const gfx::Color& /*base*/,
                         const gfx::Color& /*background*/,
                         look::ControlStateFlags /*flags*/,
                         look::BorderFlags /*borders*/) const override {
    record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                         float /*left_top_radius*/, float /*right_top_radius*/,
                         float /*left_bottom_radius*/,
                         float /*right_bottom_radius*/,
                         const gfx::Color& /*base*/,
                         const gfx::Color& /*background*/,
                         look::ControlStateFlags /*flags*/,
                         look::BorderFlags /*borders*/) const override {
    record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawButtonBackground");
  }

  void draw_button_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/, float /*radius*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawButtonBackground");
  }

  void draw_button_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      float /*left_top_radius*/, float /*right_top_radius*/,
      float /*left_bottom_radius*/, float /*right_bottom_radius*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawButtonBackground");
  }

  void draw_menu_bar_background(look::DrawContext& /*context*/,
                                gfx::Rect& /*rect*/, const gfx::Color& /*base*/,
                                look::ControlStateFlags /*flags*/,
                                look::BorderFlags /*borders*/) const override {
    record("DrawMenuBarBackground");
  }

  void draw_menu_field_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                             const gfx::Color& /*base*/,
                             const gfx::Color& /*background*/,
                             look::ControlStateFlags /*flags*/,
                             look::BorderFlags /*borders*/) const override {
    record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                             float /*radius*/, const gfx::Color& /*base*/,
                             const gfx::Color& /*background*/,
                             look::ControlStateFlags /*flags*/,
                             look::BorderFlags /*borders*/) const override {
    record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                             float /*left_top_radius*/,
                             float /*right_top_radius*/,
                             float /*left_bottom_radius*/,
                             float /*right_bottom_radius*/,
                             const gfx::Color& /*base*/,
                             const gfx::Color& /*background*/,
                             look::ControlStateFlags /*flags*/,
                             look::BorderFlags /*borders*/) const override {
    record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, bool /*popup_indicator*/,
      look::ControlStateFlags /*flags*/) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/, float /*radius*/,
      const gfx::Color& /*base*/, bool /*popup_indicator*/,
      look::ControlStateFlags /*flags*/) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      float /*left_top_radius*/, float /*right_top_radius*/,
      float /*left_bottom_radius*/, float /*right_bottom_radius*/,
      const gfx::Color& /*base*/, bool /*popup_indicator*/,
      look::ControlStateFlags /*flags*/) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_background(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                            const gfx::Color& /*base*/,
                            look::ControlStateFlags /*flags*/,
                            look::BorderFlags /*borders*/) const override {
    record("DrawMenuBackground");
  }

  void draw_menu_item_background(look::DrawContext& /*context*/,
                                 gfx::Rect& /*rect*/,
                                 const gfx::Color& /*base*/,
                                 look::ControlStateFlags /*flags*/,
                                 look::BorderFlags /*borders*/) const override {
    record("DrawMenuItemBackground");
  }

  void draw_status_bar(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                       const gfx::Color& /*base*/,
                       const gfx::Color& /*bar_color*/,
                       float /*progress_position*/) const override {
    record("DrawStatusBar");
  }

  void draw_check_box(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                      const gfx::Color& /*base*/,
                      look::ControlStateFlags /*flags*/) const override {
    record("DrawCheckBox");
  }

  void draw_radio_button(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                         const gfx::Color& /*base*/,
                         look::ControlStateFlags /*flags*/) const override {
    record("DrawRadioButton");
  }

  void draw_scroll_bar_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect1*/,
      gfx::Rect& /*rect2*/, const gfx::Color& /*base*/,
      look::ControlStateFlags /*flags*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawScrollBarBackground");
  }

  void draw_scroll_bar_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawScrollBarBackground");
  }

  void draw_scroll_view_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                              gfx::Rect /*vertical_scroll_bar_frame*/,
                              gfx::Rect /*horizontal_scroll_bar_frame*/,
                              const gfx::Color& /*base*/,
                              BorderStyle /*border_style*/,
                              look::ControlStateFlags /*flags*/,
                              look::BorderFlags /*borders*/) const override {
    record("DrawScrollViewFrame");
    rect.inset_by(1, 1);
  }

  void draw_arrow_shape(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                        const gfx::Color& /*base*/,
                        look::ArrowDirection /*direction*/,
                        look::ControlStateFlags /*flags*/,
                        float /*tint*/) const override {
    record("DrawArrowShape");
  }

  gfx::Color slider_bar_color(const look::Palette& /*palette*/,
                              const gfx::Color& /*base*/) const override {
    return {0.5F, 0.5F, 0.5F, 1};
  }

  void draw_slider_bar(look::DrawContext& /*context*/, gfx::Rect /*rect*/,
                       const gfx::Color& /*base*/,
                       gfx::Color /*left_fill_color*/,
                       gfx::Color /*right_fill_color*/, float /*slider_scale*/,
                       look::ControlStateFlags /*flags*/,
                       layout::Orientation /*orientation*/) const override {
    record("DrawSliderBar");
  }

  void draw_slider_bar(look::DrawContext& /*context*/, gfx::Rect /*rect*/,
                       const gfx::Color& /*base*/, gfx::Color /*fill_color*/,
                       look::ControlStateFlags /*flags*/,
                       layout::Orientation /*orientation*/) const override {
    record("DrawSliderBar");
  }

  void draw_slider_thumb(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                         const gfx::Color& /*base*/,
                         look::ControlStateFlags /*flags*/,
                         layout::Orientation /*orientation*/) const override {
    record("DrawSliderThumb");
  }

  void draw_slider_triangle(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawSliderTriangle");
  }

  void draw_slider_triangle(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, const gfx::Color& /*fill*/,
      look::ControlStateFlags /*flags*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawSliderTriangle");
  }

  void draw_slider_hash_marks(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, std::int32_t /*count*/,
      HashMarkLocation /*location*/, look::ControlStateFlags /*flags*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawSliderHashMarks");
  }

  void draw_active_tab(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                       const gfx::Color& /*base*/,
                       look::ControlStateFlags /*flags*/,
                       look::BorderFlags /*borders*/, look::Border /*side*/,
                       std::int32_t /*index*/, std::int32_t /*selected*/,
                       std::int32_t /*first*/,
                       std::int32_t /*last*/) const override {
    record("DrawActiveTab");
  }

  void draw_inactive_tab(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                         const gfx::Color& /*base*/,
                         look::ControlStateFlags /*flags*/,
                         look::BorderFlags /*borders*/, look::Border /*side*/,
                         std::int32_t /*index*/, std::int32_t /*selected*/,
                         std::int32_t /*first*/,
                         std::int32_t /*last*/) const override {
    record("DrawInactiveTab");
  }

  void draw_splitter(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                     const gfx::Color& /*base*/,
                     layout::Orientation /*orientation*/,
                     look::ControlStateFlags /*flags*/,
                     look::BorderFlags /*borders*/) const override {
    record("DrawSplitter");
  }

  void draw_border(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                   const gfx::Color& /*base*/, BorderStyle /*border_style*/,
                   look::ControlStateFlags /*flags*/,
                   look::BorderFlags /*borders*/) const override {
    record("DrawBorder");
  }

  void draw_raised_border(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                          const gfx::Color& /*base*/,
                          look::ControlStateFlags /*flags*/,
                          look::BorderFlags /*borders*/) const override {
    record("DrawRaisedBorder");
  }

  void draw_group_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                        const gfx::Color& /*base*/,
                        look::BorderFlags /*borders*/) const override {
    record("DrawGroupFrame");
    rect.inset_by(1, 1);
  }

  void draw_text_control_border(look::DrawContext& /*context*/,
                                gfx::Rect& /*rect*/, const gfx::Color& /*base*/,
                                look::ControlStateFlags /*flags*/,
                                look::BorderFlags /*borders*/) const override {
    record("DrawTextControlBorder");
  }

  void draw_label(look::DrawContext& /*context*/, std::string_view /*label*/,
                  gfx::Rect /*rect*/, const gfx::Color& /*base*/,
                  look::ControlStateFlags /*flags*/,
                  const gfx::Color* /*text_color*/) const override {
    record("DrawLabel");
  }

  void draw_label(look::DrawContext& /*context*/, std::string_view /*label*/,
                  gfx::Rect /*rect*/, const gfx::Color& /*base*/,
                  look::ControlStateFlags /*flags*/,
                  const layout::Alignment& /*alignment*/,
                  const gfx::Color* /*text_color*/) const override {
    record("DrawLabel");
  }

  void draw_label(look::DrawContext& /*context*/, std::string_view /*label*/,
                  const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
                  const gfx::Point& /*where*/,
                  const gfx::Color* /*text_color*/) const override {
    record("DrawLabel");
  }

  void draw_label(look::DrawContext& /*context*/, std::string_view /*label*/,
                  gfx::ImageHandle /*icon*/, gfx::Rect /*rect*/,
                  const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
                  const layout::Alignment& /*alignment*/,
                  const gfx::Color* /*text_color*/) const override {
    record("DrawLabel");
  }

  look::Insets frame_insets(const text::TextSystem& /*text*/,
                            look::FrameType /*frame_type*/,
                            look::ControlStateFlags /*flags*/) const override {
    return {.left = 1, .top = 2, .right = 3, .bottom = 4};
  }

  look::Insets background_insets(
      const text::TextSystem& /*text*/,
      look::BackgroundType /*background_type*/,
      look::ControlStateFlags /*flags*/) const override {
    return {.left = 1, .top = 2, .right = 3, .bottom = 4};
  }

  void draw_button_with_pop_up_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawButtonWithPopUpBackground");
  }

  void draw_button_with_pop_up_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/, float /*radius*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawButtonWithPopUpBackground");
  }

  void draw_button_with_pop_up_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      float /*left_top_radius*/, float /*right_top_radius*/,
      float /*left_bottom_radius*/, float /*right_bottom_radius*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawButtonWithPopUpBackground");
  }

  void draw_tab_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                      const gfx::Color& /*base*/,
                      look::ControlStateFlags /*flags*/,
                      look::BorderFlags /*borders*/,
                      BorderStyle /*border_style*/,
                      look::Border /*side*/) const override {
    record("DrawTabFrame");
    rect.inset_by(1, 1);
  }

  void draw_scroll_bar_button(look::DrawContext& /*context*/,
                              gfx::Rect /*rect*/, const gfx::Color& /*base*/,
                              const gfx::Color& /*text*/,
                              look::ControlStateFlags /*flags*/,
                              look::ArrowDirection /*direction*/,
                              layout::Orientation /*orientation*/,
                              bool /*down*/) const override {
    record("DrawScrollBarButton");
  }

  void draw_scroll_bar_thumb(look::DrawContext& /*context*/,
                             gfx::Rect& /*rect*/, const gfx::Color& /*base*/,
                             look::ControlStateFlags /*flags*/,
                             layout::Orientation /*orientation*/,
                             look::KnobStyle /*knob_style*/) const override {
    record("DrawScrollBarThumb");
  }

  void draw_scroll_bar_border(
      look::DrawContext& /*context*/, gfx::Rect /*rect*/,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      layout::Orientation /*orientation*/) const override {
    record("DrawScrollBarBorder");
  }

  float scroll_bar_width(const text::TextSystem& /*text*/,
                         layout::Orientation /*orientation*/) const override {
    return 5;
  }

 private:
  void record(const char* method) const {
    const std::scoped_lock lock(lock_);
    calls_.emplace_back(method);
  }

  mutable std::mutex lock_;
  mutable std::vector<std::string> calls_;
};

}  // namespace ngui::test
