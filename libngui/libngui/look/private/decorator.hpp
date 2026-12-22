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
// outline resizing). A look's decorator (BeDecorator ...) draws it line by
// line as Haiku does (K3), by pixels (pixel_drawing.hpp). It is the
// WindowDecorator the ported looks supply (18.9): the window's state comes
// from there (state_changed()) into Haiku's fields.
//
// Coordinates are the window's content coordinates: the content is
// {0, 0, width, height}, the frame lies around it at negative coordinates
// and beyond the size. Haiku's sizes are one less than the pixel counts; where
// its arithmetic works with them, the code here subtracts 1.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::gfx {
class Canvas;
}  // namespace ngui::gfx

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

  // The part of the frame whose colors a decorator's component_colors()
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
  using ComponentColors = std::array<gfx::Color, 7>;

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
    gfx::Rect tab_rect{};
    gfx::Rect zoom_rect{};
    gfx::Rect close_rect{};
    bool close_pressed = false;
    bool zoom_pressed = false;
    Look look = Look::titled;
    bool closable = true;
    bool zoomable = true;
    std::string title;
    std::uint32_t tab_offset = 0;
    float tab_location = 0.0F;
    float text_offset = 10.0F;
    std::string truncated_title;
    float min_tab_size = 0.0F;
    float max_tab_size = 0.0F;
  };

  // The four borders in the order Be's and Haiku's decorators draw them.
  static constexpr std::array<Component, 4> borders = {
      Component::top_border, Component::left_border, Component::bottom_border,
      Component::right_border};

  // The colors of \a component for the window's focus.
  [[nodiscard]] virtual ComponentColors component_colors(
      Component component) const = 0;
  // The border of a titled, document or modal window around \a border.
  virtual void draw_titled_border(gfx::Canvas& canvas,
                                  const gfx::Rect& border) const = 0;
  // The border of a floating window.
  virtual void draw_floating_border(gfx::Canvas& canvas,
                                    const gfx::Rect& border) const = 0;
  // The resize knob of a document window in the content's corner.
  virtual void draw_resize_knob(gfx::Canvas& canvas) const = 0;
  // The resize lines in the bottom right corner of the other borders.
  virtual void draw_resize_corner_lines(gfx::Canvas& canvas) const = 0;
  // The tab without its title and buttons.
  virtual void draw_tab_background(gfx::Canvas& canvas) const = 0;
  // The buttons on the pixels of \a rect, at least one.
  virtual void draw_close(gfx::Canvas& canvas, const gfx::Rect& rect) const = 0;
  virtual void draw_zoom(gfx::Canvas& canvas, const gfx::Rect& rect) const = 0;
  // \a size is Haiku's: one less than the pixels a button takes.
  virtual void get_button_size_and_offset(const gfx::Rect& tab_rect,
                                          float* offset, float* size,
                                          float* inset) const;

  // The palette's color of the frame and of the tab for the window's focus.
  [[nodiscard]] const gfx::Color& frame_color() const;
  [[nodiscard]] const gfx::Color& tab_color() const;
  // TabDecorator's colors of the tab and of the two buttons.
  [[nodiscard]] ComponentColors tab_colors() const;
  [[nodiscard]] ComponentColors button_colors() const;

  // The colors of the lines around the tab, at the left, the top and the
  // right: the outer ones and those one pixel inside.
  struct TabLines {
    gfx::Color outer_left_top;
    gfx::Color outer_right;
    gfx::Color inner_left;
    gfx::Color inner_top;
    gfx::Color inner_right;
  };
  void draw_tab_lines(gfx::Canvas& canvas, const TabLines& colors) const;
  // The area of the tab within its lines.
  [[nodiscard]] gfx::Rect tab_interior() const;
  // Along the bottom of the tab, over \a rows of the border.
  void draw_tab_bottom(gfx::Canvas& canvas, int rows,
                       const gfx::Color& color) const;
  // The two lines that cut the corner, \a length pixels long, off the border.
  void draw_corner_cuts(gfx::Canvas& canvas, float length,
                        const gfx::Color& color) const;

  // The line of the pixels of \a border that lies \a step pixels inside its
  // \a side (one of the four borders) and as many from the corners.
  static void draw_border_line(gfx::Canvas& canvas, Component side,
                               const gfx::Rect& border, int step,
                               const gfx::Color& color);
  // The ten dots of a focused window's knob, each a dark pixel with a light one
  // below it to the right, up and left of the pixel \a corner.
  static void draw_knob_dots(gfx::Canvas& canvas, gfx::Point corner,
                             const gfx::Color& dark, const gfx::Color& light);
  void update_colors(const Palette& palette);

  void draw_frame(gfx::Canvas& canvas) const;
  void draw_title(gfx::Canvas& canvas) const;
  void draw_buttons(gfx::Canvas& canvas) const;

  // TabDecorator's layout
  void do_layout();
  void do_tab_layout();
  void layout_tab_items();
  [[nodiscard]] float default_text_offset() const;
  [[nodiscard]] float title_width(const std::string& title) const;
  [[nodiscard]] float single_tab_offset() const;

  const text::TextSystem& text_;
  // the tab's font: a floating window's is the plain one
  text::FontRole font_role_ = text::FontRole::bold;

  Tab tab_;

  gfx::Rect title_bar_rect_{};
  gfx::Rect frame_{};
  // a document window's knob, and the resizing corner of the other borders
  gfx::Rect resize_rect_{};
  gfx::Rect resize_corner_{};
  gfx::Rect border_rect_{};
  gfx::Rect left_border_{};
  gfx::Rect top_border_{};
  gfx::Rect bottom_border_{};
  gfx::Rect right_border_{};
  std::int32_t border_width_ = 0;
  float resize_knob_size_ = 0;
  float border_resize_length_ = 0;
  bool resizable_ = true;

  // TabDecorator's colors, from the palette
  gfx::Color focus_frame_color_{};
  gfx::Color focus_tab_color_{};
  gfx::Color focus_tab_color_light_{};
  gfx::Color focus_tab_color_bevel_{};
  gfx::Color focus_tab_color_shadow_{};
  gfx::Color focus_text_color_{};
  gfx::Color non_focus_frame_color_{};
  gfx::Color non_focus_tab_color_{};
  gfx::Color non_focus_tab_color_light_{};
  gfx::Color non_focus_tab_color_bevel_{};
  gfx::Color non_focus_tab_color_shadow_{};
  gfx::Color non_focus_text_color_{};
};

}  // namespace ngui::look::details
