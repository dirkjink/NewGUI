/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The frame NewGUI draws around a window (specification 18.9): what a look
// supplies with ControlLook::create_window_decorator(), and what BWindow asks
// of it.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

namespace ngui::look {

/*! The frame of a window that NewGUI draws instead of the window system
    (BWindowFrames::Look, specification 18.9, ADR-106): its title bar,
    buttons and borders.

    A look supplies it with ControlLook::create_window_decorator(). The window
    tells it its state - window look, flags, title, focus, content size, the
    button pressed and the part under the mouse - through the setters of this
    class, which keep the state and call state_changed(); the decorator lays
    itself out there. The window then asks it for its geometry and has it
    draw itself.

    Coordinates are the window's content coordinates: the content is
    {0, 0, width, height}, the frame lies around it at negative coordinates
    and beyond the size. Rectangles are half-open (specification 4.1).

    A decorator draws only through the DrawContext it is given (rule L1).
    It belongs to the window's thread: the window calls it from there only.
    It must not outlive the look that made it, whose code it may be
    (a plugin's, 18.6); the window keeps that look while it has the
    decorator.
*/
class NGUI_EXPORT WindowDecorator {
 public:
  /*! The parts of the frame (Haiku's Decorator::Region). */
  enum class Region : std::uint8_t {
    none,         /*!< Not the frame: the content, or beside the title bar. */
    title_bar,    /*!< The title bar, Haiku's tab: it moves the window. */
    close_button, /*!< Closes the window. */
    zoom_button,  /*!< Zooms the window (BWindow::Zoom()). */
    minimize_button,    /*!< Minimizes the window (BWindow::Minimize()). */
    left_border,        /*!< The left border. */
    right_border,       /*!< The right border. */
    top_border,         /*!< The top border. */
    bottom_border,      /*!< The bottom border. */
    left_top_corner,    /*!< The left top corner. */
    left_bottom_corner, /*!< The left bottom corner. */
    right_top_corner,   /*!< The right top corner. */
    right_bottom_corner /*!< The right bottom corner, which resizes the window.
                         */
  };

  /*! NewGUI (18.9): a part of the frame where the primary mouse button
      resizes the window, with the border or corner it moves. */
  struct ResizeArea {
    gfx::Rect rect; /*!< Where, in content coordinates. */
    Region region;  /*!< A border or corner (left_border ...). */
  };

  /*! What changed, for state_changed(). */
  enum class Change : std::uint8_t {
    window_look,  /*!< set_window_look() */
    flags,        /*!< set_flags() */
    title,        /*!< set_title() */
    focus,        /*!< set_focus() */
    content_size, /*!< set_content_size() */
    pressed,      /*!< set_pressed() */
    hover         /*!< set_hover() */
  };

  explicit WindowDecorator(const text::TextSystem& text);
  /*!< A frame for a titled window, closable, zoomable,
       minimizable and resizable, without title or focus,
       around an empty content; it measures with \a text,
       which must outlive it. */
  virtual ~WindowDecorator();

  WindowDecorator(const WindowDecorator&) = delete;
  /*!< Not copyable. */
  WindowDecorator& operator=(const WindowDecorator&) = delete;
  /*!< Not copyable. */

  // The window's state, set by the window. Each setter that changes it
  // calls state_changed().

  void set_window_look(BWindowLook look);
  /*!< The window's look: titled, bordered, without
       border, document, modal or floating. */
  BWindowLook window_look() const;
  /*!< As set; BWindowLook::Titled at first. */
  void set_flags(BWindowFlags flags);
  /*!< The window's flags: those that take buttons or
       the resizing away (BWindowFlag::NotClosable,
       NotZoomable, NotMinimizable, NotResizable). */
  BWindowFlags window_flags() const;
  /*!< As set; none at first. */
  bool is_closable() const;
  /*!< Without BWindowFlag::NotClosable. */
  bool is_zoomable() const;
  /*!< Without BWindowFlag::NotZoomable. */
  bool is_minimizable() const;
  /*!< Without BWindowFlag::NotMinimizable. */
  bool is_resizable() const;
  /*!< Without BWindowFlag::NotResizable. */
  void set_title(std::string_view title);
  /*!< The window's title. */
  const std::string& title() const;
  /*!< As set; empty at first. */
  void set_focus(bool focused);
  /*!< Whether the window is the active one. */
  bool is_focus() const;
  /*!< As set; false at first. */
  void set_content_size(gfx::Size size);
  /*!< The content's size; a negative width or height
       counts as 0. */
  gfx::Size content_size() const;
  /*!< As set; {0, 0} at first. */
  void set_pressed(Region button, bool pressed);
  /*!< Whether the mouse holds \a button down (a
       release on it counts as a click). */
  bool is_pressed(Region button) const;
  /*!< Whether \a button is held down. */
  void set_hover(Region region);
  /*!< The part of the frame under the mouse,
       Region::none if the mouse is elsewhere. */
  Region hover() const;
  /*!< As set; Region::none at first. */

  // The frame, as the decorator lays it out

  virtual gfx::Rect bounds() const = 0;
  /*!< The frame and the content together. The window
       is as large as this; its left top corner is where
       the content's (0, 0) lies in the window, negated. */
  virtual std::vector<gfx::Rect> footprint() const = 0;
  /*!< The areas the frame covers; beside them the window
       is transparent and lets the mouse through, where the
       window system can (Haiku's footprint). */
  virtual gfx::Rect content_cutout() const;
  /*!< The part of the content the frame covers, which
       the content does not draw (a document window's
       resize knob); empty by default. */
  virtual gfx::RRect content_shape() const;
  /*!< NewGUI (18.16): the rounded rectangle the content is
       cut to, in content coordinates (a frame with round
       corners); an empty rectangle by default: the content
       as it is. */
  virtual Region region_at(gfx::Point where) const = 0;
  /*!< The part of the frame at \a where. */
  virtual gfx::Rect button_rect(Region button) const = 0;
  /*!< Where \a button is (close_button, zoom_button,
       minimize_button); empty if the frame has none. */
  virtual gfx::Rect title_bar_rect() const = 0;
  /*!< Where the title bar is; empty without one. */
  virtual gfx::Rect resize_rect() const;
  /*!< Where the frame resizes the window at its right
       bottom corner; empty if it does not (the default). */
  virtual std::vector<ResizeArea> resize_areas() const;
  /*!< NewGUI (18.9, interface version 16): where else
       the primary button resizes the window, by a border
       or corner, as macOS's windows do at every edge.
       None by default: Haiku moves a window by its
       borders and resizes it there with the secondary
       button. The areas belong to the footprint(), so
       that the window gets the mouse there. */

  virtual void draw(DrawContext& context) = 0;
  /*!< Draws the whole frame, in content coordinates. */

  // The title bar along the top, as Haiku's tab slides (optional)

  virtual bool set_tab_location(float offset);
  /*!< Slides the title bar \a offset pixels from the
       frame's left; true if it moved. The default does
       not slide and gives false. The frames of the
       ported looks keep the bar within the frame and
       ignore NaN. */
  virtual float tab_offset() const;
  /*!< Pixels from the frame's left; 0 by default. */

 protected:
  virtual void state_changed(Change change) = 0;
  /*!< The window's state changed as \a change says: the
       decorator lays itself out anew. */

  const text::TextSystem& text() const;
  /*!< The text system to measure the title with. */

 private:
  const text::TextSystem& text_;
  BWindowLook window_look_ = BWindowLook::Titled;
  BWindowFlags flags_;
  std::string title_;
  bool focus_ = false;
  gfx::Size content_size_{0, 0};
  Region pressed_ = Region::none;
  Region hover_ = Region::none;
};

}  // namespace ngui::look
