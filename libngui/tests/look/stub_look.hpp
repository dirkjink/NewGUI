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
// registry. All overrides; generated from ngui/ControlLook.h, so that the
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

  float default_label_spacing(const text::TextSystem&) const override {
    return 5;
  }

  float default_item_spacing(const text::TextSystem&) const override {
    return 5;
  }

  void draw_button_frame(look::DrawContext&, gfx::Rect& rect, const gfx::Color&,
                         const gfx::Color&, look::ControlStateFlags,
                         look::BorderFlags) const override {
    record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_frame(look::DrawContext&, gfx::Rect& rect, float,
                         const gfx::Color&, const gfx::Color&,
                         look::ControlStateFlags,
                         look::BorderFlags) const override {
    record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_frame(look::DrawContext&, gfx::Rect& rect, float, float,
                         float, float, const gfx::Color&, const gfx::Color&,
                         look::ControlStateFlags,
                         look::BorderFlags) const override {
    record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_background(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                              look::ControlStateFlags, look::BorderFlags,
                              layout::Orientation) const override {
    record("DrawButtonBackground");
  }

  void draw_button_background(look::DrawContext&, gfx::Rect&, float,
                              const gfx::Color&, look::ControlStateFlags,
                              look::BorderFlags,
                              layout::Orientation) const override {
    record("DrawButtonBackground");
  }

  void draw_button_background(look::DrawContext&, gfx::Rect&, float, float,
                              float, float, const gfx::Color&,
                              look::ControlStateFlags, look::BorderFlags,
                              layout::Orientation) const override {
    record("DrawButtonBackground");
  }

  void draw_menu_bar_background(look::DrawContext&, gfx::Rect&,
                                const gfx::Color&, look::ControlStateFlags,
                                look::BorderFlags) const override {
    record("DrawMenuBarBackground");
  }

  void draw_menu_field_frame(look::DrawContext&, gfx::Rect& rect,
                             const gfx::Color&, const gfx::Color&,
                             look::ControlStateFlags,
                             look::BorderFlags) const override {
    record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_frame(look::DrawContext&, gfx::Rect& rect, float,
                             const gfx::Color&, const gfx::Color&,
                             look::ControlStateFlags,
                             look::BorderFlags) const override {
    record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_frame(look::DrawContext&, gfx::Rect& rect, float, float,
                             float, float, const gfx::Color&, const gfx::Color&,
                             look::ControlStateFlags,
                             look::BorderFlags) const override {
    record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&,
                                  const gfx::Color&, bool,
                                  look::ControlStateFlags) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&, float,
                                  const gfx::Color&, bool,
                                  look::ControlStateFlags) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&, float, float,
                                  float, float, const gfx::Color&, bool,
                                  look::ControlStateFlags) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&,
                                  const gfx::Color&, look::ControlStateFlags,
                                  look::BorderFlags) const override {
    record("DrawMenuFieldBackground");
  }

  void draw_menu_background(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                            look::ControlStateFlags,
                            look::BorderFlags) const override {
    record("DrawMenuBackground");
  }

  void draw_menu_item_background(look::DrawContext&, gfx::Rect&,
                                 const gfx::Color&, look::ControlStateFlags,
                                 look::BorderFlags) const override {
    record("DrawMenuItemBackground");
  }

  void draw_status_bar(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                       const gfx::Color&, float) const override {
    record("DrawStatusBar");
  }

  void draw_check_box(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                      look::ControlStateFlags) const override {
    record("DrawCheckBox");
  }

  void draw_radio_button(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                         look::ControlStateFlags) const override {
    record("DrawRadioButton");
  }

  void draw_scroll_bar_background(look::DrawContext&, gfx::Rect&, gfx::Rect&,
                                  const gfx::Color&, look::ControlStateFlags,
                                  layout::Orientation) const override {
    record("DrawScrollBarBackground");
  }

  void draw_scroll_bar_background(look::DrawContext&, gfx::Rect&,
                                  const gfx::Color&, look::ControlStateFlags,
                                  layout::Orientation) const override {
    record("DrawScrollBarBackground");
  }

  void draw_scroll_view_frame(look::DrawContext&, gfx::Rect& rect, gfx::Rect,
                              gfx::Rect, const gfx::Color&, BorderStyle,
                              look::ControlStateFlags,
                              look::BorderFlags) const override {
    record("DrawScrollViewFrame");
    rect.inset_by(1, 1);
  }

  void draw_arrow_shape(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                        look::ArrowDirection, look::ControlStateFlags,
                        float) const override {
    record("DrawArrowShape");
  }

  gfx::Color slider_bar_color(const look::Palette&,
                              const gfx::Color&) const override {
    return {0.5f, 0.5f, 0.5f, 1};
  }

  void draw_slider_bar(look::DrawContext&, gfx::Rect, const gfx::Color&,
                       gfx::Color, gfx::Color, float, look::ControlStateFlags,
                       layout::Orientation) const override {
    record("DrawSliderBar");
  }

  void draw_slider_bar(look::DrawContext&, gfx::Rect, const gfx::Color&,
                       gfx::Color, look::ControlStateFlags,
                       layout::Orientation) const override {
    record("DrawSliderBar");
  }

  void draw_slider_thumb(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                         look::ControlStateFlags,
                         layout::Orientation) const override {
    record("DrawSliderThumb");
  }

  void draw_slider_triangle(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                            look::ControlStateFlags,
                            layout::Orientation) const override {
    record("DrawSliderTriangle");
  }

  void draw_slider_triangle(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                            const gfx::Color&, look::ControlStateFlags,
                            layout::Orientation) const override {
    record("DrawSliderTriangle");
  }

  void draw_slider_hash_marks(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                              std::int32_t, HashMarkLocation,
                              look::ControlStateFlags,
                              layout::Orientation) const override {
    record("DrawSliderHashMarks");
  }

  void draw_active_tab(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                       look::ControlStateFlags, look::BorderFlags, look::Border,
                       std::int32_t, std::int32_t, std::int32_t,
                       std::int32_t) const override {
    record("DrawActiveTab");
  }

  void draw_inactive_tab(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                         look::ControlStateFlags, look::BorderFlags,
                         look::Border, std::int32_t, std::int32_t, std::int32_t,
                         std::int32_t) const override {
    record("DrawInactiveTab");
  }

  void draw_splitter(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                     layout::Orientation, look::ControlStateFlags,
                     look::BorderFlags) const override {
    record("DrawSplitter");
  }

  void draw_border(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                   BorderStyle, look::ControlStateFlags,
                   look::BorderFlags) const override {
    record("DrawBorder");
  }

  void draw_raised_border(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                          look::ControlStateFlags,
                          look::BorderFlags) const override {
    record("DrawRaisedBorder");
  }

  void draw_group_frame(look::DrawContext&, gfx::Rect& rect, const gfx::Color&,
                        look::BorderFlags) const override {
    record("DrawGroupFrame");
    rect.inset_by(1, 1);
  }

  void draw_text_control_border(look::DrawContext&, gfx::Rect&,
                                const gfx::Color&, look::ControlStateFlags,
                                look::BorderFlags) const override {
    record("DrawTextControlBorder");
  }

  void draw_label(look::DrawContext&, std::string_view, gfx::Rect,
                  const gfx::Color&, look::ControlStateFlags,
                  const gfx::Color*) const override {
    record("DrawLabel");
  }

  void draw_label(look::DrawContext&, std::string_view, gfx::Rect,
                  const gfx::Color&, look::ControlStateFlags,
                  const layout::Alignment&, const gfx::Color*) const override {
    record("DrawLabel");
  }

  void draw_label(look::DrawContext&, std::string_view, const gfx::Color&,
                  look::ControlStateFlags, const gfx::Point&,
                  const gfx::Color*) const override {
    record("DrawLabel");
  }

  void draw_label(look::DrawContext&, std::string_view, gfx::ImageHandle,
                  gfx::Rect, const gfx::Color&, look::ControlStateFlags,
                  const layout::Alignment&, const gfx::Color*) const override {
    record("DrawLabel");
  }

  look::Insets frame_insets(const text::TextSystem&, look::FrameType,
                            look::ControlStateFlags) const override {
    return {.left = 1, .top = 2, .right = 3, .bottom = 4};
  }

  look::Insets background_insets(const text::TextSystem&, look::BackgroundType,
                                 look::ControlStateFlags) const override {
    return {.left = 1, .top = 2, .right = 3, .bottom = 4};
  }

  void draw_button_with_pop_up_background(look::DrawContext&, gfx::Rect&,
                                          const gfx::Color&,
                                          look::ControlStateFlags,
                                          look::BorderFlags,
                                          layout::Orientation) const override {
    record("DrawButtonWithPopUpBackground");
  }

  void draw_button_with_pop_up_background(look::DrawContext&, gfx::Rect&, float,
                                          const gfx::Color&,
                                          look::ControlStateFlags,
                                          look::BorderFlags,
                                          layout::Orientation) const override {
    record("DrawButtonWithPopUpBackground");
  }

  void draw_button_with_pop_up_background(look::DrawContext&, gfx::Rect&, float,
                                          float, float, float,
                                          const gfx::Color&,
                                          look::ControlStateFlags,
                                          look::BorderFlags,
                                          layout::Orientation) const override {
    record("DrawButtonWithPopUpBackground");
  }

  void draw_tab_frame(look::DrawContext&, gfx::Rect& rect, const gfx::Color&,
                      look::ControlStateFlags, look::BorderFlags, BorderStyle,
                      look::Border) const override {
    record("DrawTabFrame");
    rect.inset_by(1, 1);
  }

  void draw_scroll_bar_button(look::DrawContext&, gfx::Rect, const gfx::Color&,
                              const gfx::Color&, look::ControlStateFlags,
                              look::ArrowDirection, layout::Orientation,
                              bool) const override {
    record("DrawScrollBarButton");
  }

  void draw_scroll_bar_thumb(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                             look::ControlStateFlags, layout::Orientation,
                             look::KnobStyle) const override {
    record("DrawScrollBarThumb");
  }

  void draw_scroll_bar_border(look::DrawContext&, gfx::Rect, const gfx::Color&,
                              look::ControlStateFlags,
                              layout::Orientation) const override {
    record("DrawScrollBarBorder");
  }

  float scroll_bar_width(const text::TextSystem&,
                         layout::Orientation) const override {
    return 5;
  }

 private:
  void record(const char* method) const {
    const std::scoped_lock lock(lock_);
    calls_.push_back(method);
  }

  mutable std::mutex lock_;
  mutable std::vector<std::string> calls_;
};

}  // namespace ngui::test
