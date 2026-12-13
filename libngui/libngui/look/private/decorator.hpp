/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The frame of a window drawn by NewGUI instead of the window system
// (specification 24, point 9): Haiku's Decorator and TabDecorator of the
// app_server, for the one tab a window has here (no stack and tile, no
// outline resizing). A look's decorator (BeDecorator ...) draws it through
// the compatibility layer, line by line as Haiku does (K3). It is the
// WindowDecorator the ported looks supply (18.9): the window's state comes
// from there (state_changed()) into Haiku's fields.
//
// Coordinates are the window's content coordinates: the content is
// {0, 0, width, height}, the frame lies around it at negative coordinates
// and beyond the size. Internally Haiku's inclusive BRects with the content
// at BRect(0, 0, width - 1, height - 1); outside half-open gfx::Rects.

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>

namespace ngui::text {
class TextSystem;
}  // namespace ngui::text

namespace ngui::look::details {

class Decorator : public WindowDecorator {
 public:
  /// Haiku's window_look as far as NewGUI's windows have it.
  enum class Look : std::uint8_t {
    titled,     ///< B_TITLED_WINDOW_LOOK
    bordered,   ///< B_BORDERED_WINDOW_LOOK
    no_border,  ///< B_NO_BORDER_WINDOW_LOOK
    /// B_DOCUMENT_WINDOW_LOOK: titled, the resize knob in the content's corner
    document,
    modal,  ///< B_MODAL_WINDOW_LOOK: the titled border without a tab
    /// B_FLOATING_WINDOW_LOOK: a thinner border, a smaller tab in the plain
    /// font
    floating
  };

  explicit Decorator(const text::TextSystem& text);
  ~Decorator() override;

  /// Whether \a look has a tab (Titled, Document, Floating).
  static bool has_tab(Look look);
  /// Whether \a look's border is the full one of titled windows, with its
  /// resize corner (Titled, Document, Modal).
  static bool has_titled_border(Look look);

  [[nodiscard]] Look get_look() const;
  [[nodiscard]] const std::string& truncated_title() const;
  [[nodiscard]] float tab_location() const;
  // Haiku's tabLocation: 0 at the left, 1 at the
  // right.

  // WindowDecorator
  bool set_tab_location(float location) override;
  // Pixels from the left of the frame, limited as
  // Haiku's _SetTabLocation(); true if it moved.
  [[nodiscard]] float tab_offset() const override;

  [[nodiscard]] gfx::Rect bounds() const override;
  // The frame and the content, half-open.
  [[nodiscard]] std::vector<gfx::Rect> footprint() const override;
  // The areas the frame covers (borders, tab).
  [[nodiscard]] gfx::Rect content_cutout() const override;
  // the part of the content the frame covers: a
  // resizable document window's knob; empty else
  [[nodiscard]] gfx::Rect button_rect(Region button) const override;
  // The close or zoom button; Haiku's frames have
  // no minimize button.
  [[nodiscard]] gfx::Rect title_bar_rect() const override;
  // The tab.
  [[nodiscard]] gfx::Rect resize_rect() const override;
  // Where the frame resizes at the bottom right
  // corner; empty if it does not.
  [[nodiscard]] Region region_at(gfx::Point where) const override;

  void draw(DrawContext& context) override;
  // The whole frame, in content coordinates.

  [[nodiscard]] gfx::Rect tab_rect() const;
  [[nodiscard]] gfx::Rect close_rect() const;
  [[nodiscard]] gfx::Rect zoom_rect() const;
  [[nodiscard]] float border_width() const;
  [[nodiscard]] float tab_height() const;
  // The tab's rows above the border.

 protected:
  // WindowDecorator: the window's state into Haiku's fields, as Haiku's
  // setters (set_look(), set_flags(), set_title() ...) take it
  void state_changed(Change change) override;

  // TabDecorator's colors of a component, by these indices.
  enum {
    color_tab_frame_light = 0,
    color_tab_frame_dark = 1,
    color_tab = 2,
    color_tab_light = 3,
    color_tab_bevel = 4,
    color_tab_shadow = 5,
    color_tab_text = 6
  };

  enum { color_button = 0, color_button_light = 1 };

  enum Component {
    component_tab,
    component_close_button,
    component_zoom_button,
    component_left_border,
    component_right_border,
    component_top_border,
    component_bottom_border,
    component_resize_corner
  };

  using ComponentColors = std::array<compat::rgb_color, 7>;

  // Haiku's Decorator::Tab, the one tab.
  struct Tab {
    compat::BRect tab_rect;
    compat::BRect zoom_rect;
    compat::BRect close_rect;
    bool close_pressed = false;
    bool zoom_pressed = false;
    Look look = Look::titled;
    bool closable = true;
    bool zoomable = true;
    bool is_focused = false;
    std::string title;
    std::uint32_t tab_offset = 0;
    float tab_location = 0.0F;
    float text_offset = 10.0F;
    std::string truncated_title;
    bool button_focus = false;
    float min_tab_size = 0.0F;
    float max_tab_size = 0.0F;
  };

  virtual void draw_frame(compat::CompatView& view, compat::BRect rect) = 0;
  virtual void draw_tab(compat::CompatView& view, Tab* tab,
                        compat::BRect rect) = 0;
  virtual void draw_title(compat::CompatView& view, Tab* tab,
                          compat::BRect rect) = 0;
  virtual void draw_close(compat::CompatView& view, Tab* tab,
                          compat::BRect rect) = 0;
  virtual void draw_zoom(compat::CompatView& view, Tab* tab,
                         compat::BRect rect) = 0;
  virtual void get_button_size_and_offset(const compat::BRect& tab_rect,
                                          float* offset, float* size,
                                          float* inset) const;

  void draw_buttons(compat::CompatView& view, Tab* tab,
                    const compat::BRect& invalid);
  void update_colors(const Palette& palette);

  static bool has_focus(const Tab* tab);

  // TabDecorator's layout
  void do_layout();
  void do_tab_layout();
  void layout_tab_items(Tab* tab, const compat::BRect& tab_rect);
  [[nodiscard]] float default_text_offset() const;
  [[nodiscard]] float title_width(const std::string& title) const;
  float single_tab_offset_and_size(float& tab_size) const;

  const text::TextSystem& text_;
  compat::BFont font_;

  Tab tab_;
  Tab* top_tab_ = &tab_;

  compat::BRect title_bar_rect_;
  compat::BRect frame_;
  compat::BRect resize_rect_;
  compat::BRect border_rect_;
  compat::BRect left_border_;
  compat::BRect top_border_;
  compat::BRect bottom_border_;
  compat::BRect right_border_;
  std::int32_t border_width_ = 0;
  float resize_knob_size_ = 0;
  float border_resize_length_ = 0;
  bool resizable_ = true;

  // TabDecorator's colors, from the palette
  compat::rgb_color focus_frame_color_{};
  compat::rgb_color focus_tab_color_{};
  compat::rgb_color focus_tab_color_light_{};
  compat::rgb_color focus_tab_color_bevel_{};
  compat::rgb_color focus_tab_color_shadow_{};
  compat::rgb_color focus_text_color_{};
  compat::rgb_color non_focus_frame_color_{};
  compat::rgb_color non_focus_tab_color_{};
  compat::rgb_color non_focus_tab_color_light_{};
  compat::rgb_color non_focus_tab_color_bevel_{};
  compat::rgb_color non_focus_tab_color_shadow_{};
  compat::rgb_color non_focus_text_color_{};
};

/// The decorator of the look \a look_id ("be" ...), nullptr for a look without
/// one (the window system's frame stays).
std::unique_ptr<Decorator> make_decorator(std::string_view look_id,
                                          const text::TextSystem& text);

}  // namespace ngui::look::details
