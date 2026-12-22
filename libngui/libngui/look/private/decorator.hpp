/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/servers/app/decorator/Decorator.h and TabDecorator.h
 * (commit b1d497bb69)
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

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::text {
class TextSystem;
}  // namespace ngui::text

namespace ngui::look::details {

class Decorator;

/// The decorator of the look \a look_id ("be" ...), laid out; nullptr for a
/// look without one (the window system's frame stays).
[[nodiscard]] std::unique_ptr<Decorator> make_decorator(
    std::string_view look_id, const text::TextSystem& text);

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

  // Not laid out yet: make_decorator() does that once the object is whole,
  // because the layout asks the subclass for its button sizes.
  explicit Decorator(const text::TextSystem& text);

  /// Whether \a look has a tab (Look::titled, Look::document, Look::floating).
  static bool has_tab(Look look);
  /// Whether \a look's border is the full one of titled windows, with its
  /// resize corner (Look::titled, Look::document, Look::modal).
  static bool has_titled_border(Look look);

  [[nodiscard]] Look get_look() const;
  [[nodiscard]] const std::string& truncated_title() const;
  // Haiku's tabLocation: where the tab stands within the room it can slide
  // in, 0 at the left, 1 at the right (set_tab_offset() takes pixels).
  [[nodiscard]] float tab_location() const;

  // WindowDecorator

  // Pixels from the left of the frame, limited as Haiku's _SetTabLocation();
  // true if it moved.
  bool set_tab_offset(float offset) override;
  [[nodiscard]] float tab_offset() const override;

  // The frame and the content, half-open.
  [[nodiscard]] gfx::Rect bounds() const override;
  // The areas the frame covers (borders, tab).
  [[nodiscard]] std::vector<gfx::Rect> footprint() const override;
  // The part of the content the frame covers: a resizable document window's
  // knob; empty else.
  [[nodiscard]] gfx::Rect content_cutout() const override;
  // The close or zoom button; Haiku's frames have no minimize button.
  [[nodiscard]] gfx::Rect button_rect(Region button) const override;
  // The tab.
  [[nodiscard]] gfx::Rect title_bar_rect() const override;
  // Where the frame resizes at the bottom right corner; empty if it does not.
  [[nodiscard]] gfx::Rect resize_rect() const override;
  [[nodiscard]] Region region_at(gfx::Point where) const override;

  // The whole frame, in content coordinates.
  void draw(DrawContext& context) override;

  [[nodiscard]] gfx::Rect tab_rect() const;
  [[nodiscard]] gfx::Rect close_rect() const;
  [[nodiscard]] gfx::Rect zoom_rect() const;
  [[nodiscard]] float border_width() const;
  // The tab's rows above the border.
  [[nodiscard]] float tab_height() const;

 protected:
  // lays the new decorator out (do_layout())
  friend std::unique_ptr<Decorator> make_decorator(
      std::string_view look_id, const text::TextSystem& text);

  // WindowDecorator: the window's state into Haiku's fields, as Haiku's
  // setters (set_look(), set_flags(), set_title() ...) take it
  void state_changed(Change change) override;

  // The part of the frame whose colors a decorator's get_component_colors()
  // gives (TabDecorator's Component).
  enum class Component : std::uint8_t {
    tab,
    close_button,
    zoom_button,
    left_border,
    right_border,
    top_border,
    bottom_border,
    resize_corner
  };

  // TabDecorator's colors of one component. What an entry means depends on
  // the component: the constants below index the colors of the tab and of the
  // two buttons; the borders and the resize corner use the first six by
  // number, as each decorator draws its bevel.
  using ComponentColors = std::array<compat::RgbColor, 7>;

  // Indices into the ComponentColors of Component::tab.
  static constexpr std::size_t color_tab_frame_light = 0;
  static constexpr std::size_t color_tab_frame_dark = 1;
  static constexpr std::size_t color_tab = 2;
  static constexpr std::size_t color_tab_light = 3;
  static constexpr std::size_t color_tab_bevel = 4;
  static constexpr std::size_t color_tab_shadow = 5;
  static constexpr std::size_t color_tab_text = 6;

  // Indices into the ComponentColors of Component::close_button and
  // Component::zoom_button.
  static constexpr std::size_t color_button = 0;
  static constexpr std::size_t color_button_light = 1;

  // Haiku's Decorator::Tab, the one tab.
  struct Tab {
    compat::Rect tab_rect;
    compat::Rect zoom_rect;
    compat::Rect close_rect;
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

  virtual void draw_frame(compat::CompatView& view, compat::Rect rect) = 0;
  virtual void draw_tab(compat::CompatView& view, Tab* tab,
                        compat::Rect rect) = 0;
  virtual void draw_title(compat::CompatView& view, Tab* tab,
                          compat::Rect rect) = 0;
  virtual void draw_close(compat::CompatView& view, Tab* tab,
                          compat::Rect rect) = 0;
  virtual void draw_zoom(compat::CompatView& view, Tab* tab,
                         compat::Rect rect) = 0;
  virtual void get_button_size_and_offset(const compat::Rect& tab_rect,
                                          float* offset, float* size,
                                          float* inset) const;

  void draw_buttons(compat::CompatView& view, Tab* tab,
                    const compat::Rect& invalid);
  void update_colors(const Palette& palette);

  static bool has_focus(const Tab* tab);

  // TabDecorator's layout
  void do_layout();
  void do_tab_layout();
  void layout_tab_items(Tab* tab, const compat::Rect& tab_rect);
  [[nodiscard]] float default_text_offset() const;
  [[nodiscard]] float title_width(const std::string& title) const;
  float single_tab_offset_and_size(float& tab_size) const;

  const text::TextSystem& text_;
  compat::Font font_;

  Tab tab_;
  Tab* top_tab_ = &tab_;

  compat::Rect title_bar_rect_;
  compat::Rect frame_;
  compat::Rect resize_rect_;
  compat::Rect border_rect_;
  compat::Rect left_border_;
  compat::Rect top_border_;
  compat::Rect bottom_border_;
  compat::Rect right_border_;
  std::int32_t border_width_ = 0;
  float resize_knob_size_ = 0;
  float border_resize_length_ = 0;
  bool resizable_ = true;

  // TabDecorator's colors, from the palette
  compat::RgbColor focus_frame_color_{};
  compat::RgbColor focus_tab_color_{};
  compat::RgbColor focus_tab_color_light_{};
  compat::RgbColor focus_tab_color_bevel_{};
  compat::RgbColor focus_tab_color_shadow_{};
  compat::RgbColor focus_text_color_{};
  compat::RgbColor non_focus_frame_color_{};
  compat::RgbColor non_focus_tab_color_{};
  compat::RgbColor non_focus_tab_color_light_{};
  compat::RgbColor non_focus_tab_color_bevel_{};
  compat::RgbColor non_focus_tab_color_shadow_{};
  compat::RgbColor non_focus_text_color_{};
};

}  // namespace ngui::look::details
