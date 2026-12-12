/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <mutex>
#include <string>
#include <vector>

#include <libngui/look/control_look.hpp>

namespace ngui::test {

// A look that draws nothing and records which methods were called, in
// order. Every draw_…_frame() method shrinks the rectangle by 1 on each side
// (L6). For tests of the ControlLook interface, of controls and of the look
// registry. All overrides; generated from ngui/ControlLook.h, so that the
// stub breaks the build when the interface changes.
class StubLook : public look::ControlLook {
 public:
  std::vector<std::string> Calls() const {
    const std::scoped_lock lock(fLock);
    return fCalls;
  }

  look::LookInfo info() const override {
    return {"stub", "Stub", 1, look::ConformanceLevel::c1, {}};
  }

  layout::Alignment default_label_alignment() const override {
    return {layout::HorizontalAlignment::left,
            layout::VerticalAlignment::middle};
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
    Record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_frame(look::DrawContext&, gfx::Rect& rect, float,
                         const gfx::Color&, const gfx::Color&,
                         look::ControlStateFlags,
                         look::BorderFlags) const override {
    Record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_frame(look::DrawContext&, gfx::Rect& rect, float, float,
                         float, float, const gfx::Color&, const gfx::Color&,
                         look::ControlStateFlags,
                         look::BorderFlags) const override {
    Record("DrawButtonFrame");
    rect.inset_by(1, 1);
  }

  void draw_button_background(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                              look::ControlStateFlags, look::BorderFlags,
                              layout::Orientation) const override {
    Record("DrawButtonBackground");
  }

  void draw_button_background(look::DrawContext&, gfx::Rect&, float,
                              const gfx::Color&, look::ControlStateFlags,
                              look::BorderFlags,
                              layout::Orientation) const override {
    Record("DrawButtonBackground");
  }

  void draw_button_background(look::DrawContext&, gfx::Rect&, float, float,
                              float, float, const gfx::Color&,
                              look::ControlStateFlags, look::BorderFlags,
                              layout::Orientation) const override {
    Record("DrawButtonBackground");
  }

  void draw_menu_bar_background(look::DrawContext&, gfx::Rect&,
                                const gfx::Color&, look::ControlStateFlags,
                                look::BorderFlags) const override {
    Record("DrawMenuBarBackground");
  }

  void draw_menu_field_frame(look::DrawContext&, gfx::Rect& rect,
                             const gfx::Color&, const gfx::Color&,
                             look::ControlStateFlags,
                             look::BorderFlags) const override {
    Record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_frame(look::DrawContext&, gfx::Rect& rect, float,
                             const gfx::Color&, const gfx::Color&,
                             look::ControlStateFlags,
                             look::BorderFlags) const override {
    Record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_frame(look::DrawContext&, gfx::Rect& rect, float, float,
                             float, float, const gfx::Color&, const gfx::Color&,
                             look::ControlStateFlags,
                             look::BorderFlags) const override {
    Record("DrawMenuFieldFrame");
    rect.inset_by(1, 1);
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&,
                                  const gfx::Color&, bool,
                                  look::ControlStateFlags) const override {
    Record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&, float,
                                  const gfx::Color&, bool,
                                  look::ControlStateFlags) const override {
    Record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&, float, float,
                                  float, float, const gfx::Color&, bool,
                                  look::ControlStateFlags) const override {
    Record("DrawMenuFieldBackground");
  }

  void draw_menu_field_background(look::DrawContext&, gfx::Rect&,
                                  const gfx::Color&, look::ControlStateFlags,
                                  look::BorderFlags) const override {
    Record("DrawMenuFieldBackground");
  }

  void draw_menu_background(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                            look::ControlStateFlags,
                            look::BorderFlags) const override {
    Record("DrawMenuBackground");
  }

  void draw_menu_item_background(look::DrawContext&, gfx::Rect&,
                                 const gfx::Color&, look::ControlStateFlags,
                                 look::BorderFlags) const override {
    Record("DrawMenuItemBackground");
  }

  void draw_status_bar(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                       const gfx::Color&, float) const override {
    Record("DrawStatusBar");
  }

  void draw_check_box(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                      look::ControlStateFlags) const override {
    Record("DrawCheckBox");
  }

  void draw_radio_button(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                         look::ControlStateFlags) const override {
    Record("DrawRadioButton");
  }

  void draw_scroll_bar_background(look::DrawContext&, gfx::Rect&, gfx::Rect&,
                                  const gfx::Color&, look::ControlStateFlags,
                                  layout::Orientation) const override {
    Record("DrawScrollBarBackground");
  }

  void draw_scroll_bar_background(look::DrawContext&, gfx::Rect&,
                                  const gfx::Color&, look::ControlStateFlags,
                                  layout::Orientation) const override {
    Record("DrawScrollBarBackground");
  }

  void draw_scroll_view_frame(look::DrawContext&, gfx::Rect& rect, gfx::Rect,
                              gfx::Rect, const gfx::Color&, BorderStyle,
                              look::ControlStateFlags,
                              look::BorderFlags) const override {
    Record("DrawScrollViewFrame");
    rect.inset_by(1, 1);
  }

  void draw_arrow_shape(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                        look::ArrowDirection, look::ControlStateFlags,
                        float) const override {
    Record("DrawArrowShape");
  }

  gfx::Color slider_bar_color(const look::Palette&,
                              const gfx::Color&) const override {
    return {0.5f, 0.5f, 0.5f, 1};
  }

  void draw_slider_bar(look::DrawContext&, gfx::Rect, const gfx::Color&,
                       gfx::Color, gfx::Color, float, look::ControlStateFlags,
                       layout::Orientation) const override {
    Record("DrawSliderBar");
  }

  void draw_slider_bar(look::DrawContext&, gfx::Rect, const gfx::Color&,
                       gfx::Color, look::ControlStateFlags,
                       layout::Orientation) const override {
    Record("DrawSliderBar");
  }

  void draw_slider_thumb(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                         look::ControlStateFlags,
                         layout::Orientation) const override {
    Record("DrawSliderThumb");
  }

  void draw_slider_triangle(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                            look::ControlStateFlags,
                            layout::Orientation) const override {
    Record("DrawSliderTriangle");
  }

  void draw_slider_triangle(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                            const gfx::Color&, look::ControlStateFlags,
                            layout::Orientation) const override {
    Record("DrawSliderTriangle");
  }

  void draw_slider_hash_marks(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                              std::int32_t, HashMarkLocation,
                              look::ControlStateFlags,
                              layout::Orientation) const override {
    Record("DrawSliderHashMarks");
  }

  void draw_active_tab(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                       look::ControlStateFlags, look::BorderFlags, look::Border,
                       std::int32_t, std::int32_t, std::int32_t,
                       std::int32_t) const override {
    Record("DrawActiveTab");
  }

  void draw_inactive_tab(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                         look::ControlStateFlags, look::BorderFlags,
                         look::Border, std::int32_t, std::int32_t, std::int32_t,
                         std::int32_t) const override {
    Record("DrawInactiveTab");
  }

  void draw_splitter(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                     layout::Orientation, look::ControlStateFlags,
                     look::BorderFlags) const override {
    Record("DrawSplitter");
  }

  void draw_border(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                   BorderStyle, look::ControlStateFlags,
                   look::BorderFlags) const override {
    Record("DrawBorder");
  }

  void draw_raised_border(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                          look::ControlStateFlags,
                          look::BorderFlags) const override {
    Record("DrawRaisedBorder");
  }

  void draw_group_frame(look::DrawContext&, gfx::Rect& rect, const gfx::Color&,
                        look::BorderFlags) const override {
    Record("DrawGroupFrame");
    rect.inset_by(1, 1);
  }

  void draw_text_control_border(look::DrawContext&, gfx::Rect&,
                                const gfx::Color&, look::ControlStateFlags,
                                look::BorderFlags) const override {
    Record("DrawTextControlBorder");
  }

  void draw_label(look::DrawContext&, std::string_view, gfx::Rect,
                  const gfx::Color&, look::ControlStateFlags,
                  const gfx::Color*) const override {
    Record("DrawLabel");
  }

  void draw_label(look::DrawContext&, std::string_view, gfx::Rect,
                  const gfx::Color&, look::ControlStateFlags,
                  const layout::Alignment&, const gfx::Color*) const override {
    Record("DrawLabel");
  }

  void draw_label(look::DrawContext&, std::string_view, const gfx::Color&,
                  look::ControlStateFlags, const gfx::Point&,
                  const gfx::Color*) const override {
    Record("DrawLabel");
  }

  void draw_label(look::DrawContext&, std::string_view, gfx::ImageHandle,
                  gfx::Rect, const gfx::Color&, look::ControlStateFlags,
                  const layout::Alignment&, const gfx::Color*) const override {
    Record("DrawLabel");
  }

  look::Insets frame_insets(const text::TextSystem&, look::FrameType,
                            look::ControlStateFlags) const override {
    return {1, 2, 3, 4};
  }

  look::Insets background_insets(const text::TextSystem&, look::BackgroundType,
                                 look::ControlStateFlags) const override {
    return {1, 2, 3, 4};
  }

  void draw_button_with_pop_up_background(look::DrawContext&, gfx::Rect&,
                                          const gfx::Color&,
                                          look::ControlStateFlags,
                                          look::BorderFlags,
                                          layout::Orientation) const override {
    Record("DrawButtonWithPopUpBackground");
  }

  void draw_button_with_pop_up_background(look::DrawContext&, gfx::Rect&, float,
                                          const gfx::Color&,
                                          look::ControlStateFlags,
                                          look::BorderFlags,
                                          layout::Orientation) const override {
    Record("DrawButtonWithPopUpBackground");
  }

  void draw_button_with_pop_up_background(look::DrawContext&, gfx::Rect&, float,
                                          float, float, float,
                                          const gfx::Color&,
                                          look::ControlStateFlags,
                                          look::BorderFlags,
                                          layout::Orientation) const override {
    Record("DrawButtonWithPopUpBackground");
  }

  void draw_tab_frame(look::DrawContext&, gfx::Rect& rect, const gfx::Color&,
                      look::ControlStateFlags, look::BorderFlags, BorderStyle,
                      look::Border) const override {
    Record("DrawTabFrame");
    rect.inset_by(1, 1);
  }

  void draw_scroll_bar_button(look::DrawContext&, gfx::Rect, const gfx::Color&,
                              const gfx::Color&, look::ControlStateFlags,
                              look::ArrowDirection, layout::Orientation,
                              bool) const override {
    Record("DrawScrollBarButton");
  }

  void draw_scroll_bar_thumb(look::DrawContext&, gfx::Rect&, const gfx::Color&,
                             look::ControlStateFlags, layout::Orientation,
                             look::KnobStyle) const override {
    Record("DrawScrollBarThumb");
  }

  void draw_scroll_bar_border(look::DrawContext&, gfx::Rect, const gfx::Color&,
                              look::ControlStateFlags,
                              layout::Orientation) const override {
    Record("DrawScrollBarBorder");
  }

  float scroll_bar_width(const text::TextSystem&,
                         layout::Orientation) const override {
    return 5;
  }

 private:
  void Record(const char* method) const {
    const std::scoped_lock lock(fLock);
    fCalls.push_back(method);
  }

  mutable std::mutex fLock;
  mutable std::vector<std::string> fCalls;
};

}  // namespace ngui::test
