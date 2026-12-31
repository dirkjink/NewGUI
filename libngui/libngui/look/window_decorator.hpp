// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief WindowDecorator: the window frame NewGUI draws itself.

// The frame NewGUI draws around a window (specification 18.9): what a look
// supplies with ControlLook::create_window_decorator(), and what Window asks
// of it.

#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window_defs.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::look {

/// The frame of a window that NewGUI draws instead of the window system
/// (WindowFrames::look, specification 18.9, ADR-106): its title bar, buttons
/// and borders.
///
/// A look supplies it with ControlLook::create_window_decorator(). The window
/// tells it its state - window look, flags, title, focus, content size, the
/// button pressed and the part under the mouse - through the setters of this
/// class, which keep the state and call state_changed(); the decorator lays
/// itself out there. The window then asks it for its geometry and has it draw
/// itself.
///
/// Coordinates are the window's content coordinates: the content is {0, 0,
/// width, height}, the frame lies around it at negative coordinates and beyond
/// the size. Rectangles are half-open (specification 4.1).
///
/// A decorator draws only through the DrawContext it is given (rule L1). It
/// belongs to the window's thread: the window calls it from there only. It must
/// not outlive the look that made it, whose code it may be (a plugin's, 18.6);
/// the window keeps that look while it has the decorator.
class LIBNGUI_EXPORT WindowDecorator {
 public:
  /// The parts of the frame (Haiku's Decorator::Region).
  enum class Region : std::uint8_t {
    none,             ///< Not the frame: the content, or beside the title bar.
    title_bar,        ///< The title bar, Haiku's tab: it moves the window.
    close_button,     ///< Closes the window.
    zoom_button,      ///< Zooms the window (Window::zoom()).
    minimize_button,  ///< Minimizes the window (Window::minimize()).
    left_border,      ///< The left border.
    right_border,     ///< The right border.
    top_border,       ///< The top border.
    bottom_border,    ///< The bottom border.
    left_top_corner,  ///< The left top corner.
    left_bottom_corner,  ///< The left bottom corner.
    right_top_corner,    ///< The right top corner.
    /// The right bottom corner, which resizes the window.
    right_bottom_corner
  };

  /// NewGUI (18.9): a part of the frame where the primary mouse button resizes
  /// the window, with the border or corner it moves.
  struct ResizeArea {
    gfx::Rect rect;  ///< Where, in content coordinates.
    Region region;   ///< A border or corner (left_border ...).
  };

  /// What changed, for state_changed().
  enum class Change : std::uint8_t {
    window_look,   ///< set_window_look()
    flags,         ///< set_flags()
    title,         ///< set_title()
    focus,         ///< set_focus()
    content_size,  ///< set_content_size()
    pressed,       ///< set_pressed()
    hover          ///< set_hover()
  };

  /// A frame for a titled window, closable, zoomable, minimizable and
  /// resizable, without title or focus, around an empty content; it measures
  /// with \a text, which must outlive it.
  /// \param text The text system it measures the title with; not owned, it must
  /// outlive the decorator.
  explicit WindowDecorator(const text::TextSystem& text);
  virtual ~WindowDecorator();

  /// Not copyable.
  WindowDecorator(const WindowDecorator&) = delete;
  /// Not copyable.
  WindowDecorator& operator=(const WindowDecorator&) = delete;
  WindowDecorator(WindowDecorator&&) = delete;
  WindowDecorator& operator=(WindowDecorator&&) = delete;

  // The window's state, set by the window. Each setter that changes it
  // calls state_changed().

  /// The window's look: titled, bordered, without border, document, modal or
  /// floating.
  /// \param look The window's look.
  void set_window_look(WindowLook look);
  /// As set; WindowLook::titled at first.
  /// \return The window's look; WindowLook::titled at first.
  [[nodiscard]] WindowLook window_look() const;
  /// The window's flags: those that take buttons or the resizing away
  /// (WindowFlag::not_closable, not_zoomable, not_minimizable, not_resizable).
  /// \param flags The window's flags.
  void set_flags(WindowFlags flags);
  /// As set; none at first.
  /// \return The window's flags; none at first.
  [[nodiscard]] WindowFlags window_flags() const;
  /// Without WindowFlag::not_closable.
  /// \return true unless the flags have WindowFlag::not_closable.
  [[nodiscard]] bool is_closable() const;
  /// Without WindowFlag::not_zoomable.
  /// \return true unless the flags have WindowFlag::not_zoomable.
  [[nodiscard]] bool is_zoomable() const;
  /// Without WindowFlag::not_minimizable.
  /// \return true unless the flags have WindowFlag::not_minimizable.
  [[nodiscard]] bool is_minimizable() const;
  /// Without WindowFlag::not_resizable.
  /// \return true unless the flags have WindowFlag::not_resizable.
  [[nodiscard]] bool is_resizable() const;
  /// The window's title.
  /// \param title The window's title, UTF-8; empty for none.
  void set_title(std::string_view title);
  /// As set; empty at first.
  /// \return The window's title; empty at first.
  [[nodiscard]] const std::string& title() const;
  /// Whether the window is the active one.
  /// \param focused true if the window is the active one.
  void set_focus(bool focused);
  /// As set; false at first.
  /// \return Whether the window is the active one; false at first.
  [[nodiscard]] bool is_focus() const;
  /// The content's size; a negative width or height counts as 0.
  /// \param size The content's size, in logical pixels; a negative width or
  /// height counts as 0.
  void set_content_size(gfx::Size size);
  /// As set; {0, 0} at first.
  /// \return The content's size, in logical pixels; {0, 0} at first.
  [[nodiscard]] gfx::Size content_size() const;
  /// Whether the mouse holds \a button down (a release on it counts as a
  /// click).
  /// \param button The part of the frame, usually a button; one part at a time
  /// is pressed.
  /// \param pressed true when the button goes down, false when it is released;
  /// releasing a part that is not pressed changes nothing.
  void set_pressed(Region button, bool pressed);
  /// Whether \a button is held down.
  /// \param button The part of the frame to ask for.
  /// \return Whether \a button is held down; false for Region::none.
  [[nodiscard]] bool is_pressed(Region button) const;
  /// The part of the frame under the mouse, Region::none if the mouse is
  /// elsewhere.
  /// \param region The part under the mouse; Region::none if the mouse is
  /// elsewhere.
  void set_hover(Region region);
  /// As set; Region::none at first.
  /// \return The part under the mouse; Region::none at first.
  [[nodiscard]] Region hover() const;

  // The frame, as the decorator lays it out

  /// The frame and the content together. The window is as large as this; its
  /// left top corner is where the content's (0, 0) lies in the window, negated.
  /// \return The frame and the content together, in content coordinates.
  [[nodiscard]] virtual gfx::Rect bounds() const = 0;
  /// The areas the frame covers; beside them the window is transparent and lets
  /// the mouse through, where the window system can (Haiku's footprint).
  /// \return The rectangles the frame covers, in content coordinates.
  [[nodiscard]] virtual std::vector<gfx::Rect> footprint() const = 0;
  /// The part of the content the frame covers, which the content does not draw
  /// (a document window's resize knob); empty by default.
  /// \return The covered part, in content coordinates; empty by default.
  [[nodiscard]] virtual gfx::Rect content_cutout() const;
  /// NewGUI (18.16): the rounded rectangle the content is cut to, in content
  /// coordinates (a frame with round corners); an empty rectangle by default:
  /// the content as it is.
  /// \return The rounded rectangle, in content coordinates; an empty one by
  /// default.
  [[nodiscard]] virtual gfx::RRect content_shape() const;
  /// The part of the frame at \a where.
  /// \param where The point, in content coordinates.
  /// \return The part of the frame at \a where; Region::none for the content or
  /// outside the frame.
  [[nodiscard]] virtual Region region_at(gfx::Point where) const = 0;
  /// Where \a button is (close_button, zoom_button, minimize_button); empty if
  /// the frame has none.
  /// \param button close_button, zoom_button or minimize_button.
  /// \return Where \a button is, in content coordinates; empty if the frame has
  /// none.
  [[nodiscard]] virtual gfx::Rect button_rect(Region button) const = 0;
  /// Where the title bar is; empty without one.
  /// \return Where the title bar is, in content coordinates; empty without one.
  [[nodiscard]] virtual gfx::Rect title_bar_rect() const = 0;
  /// Where the frame resizes the window at its right bottom corner; empty if it
  /// does not (the default).
  /// \return The resize area at the right bottom corner, in content
  /// coordinates; empty if there is none.
  [[nodiscard]] virtual gfx::Rect resize_rect() const;
  /// NewGUI (18.9, interface version 16): where else the primary button resizes
  /// the window, by a border or corner, as macOS's windows do at every edge.
  /// None by default: Haiku moves a window by its borders and resizes it there
  /// with the secondary button. The areas belong to the footprint(), so that
  /// the window gets the mouse there. Where an area lies under one of the
  /// frame's buttons, the button gets the mouse.
  /// \return The areas with the border or corner each one moves; empty by
  /// default.
  [[nodiscard]] virtual std::vector<ResizeArea> resize_areas() const;

  /// Draws the whole frame, in content coordinates.
  /// \param context The context to draw through; the only way the decorator
  /// draws.
  virtual void draw(DrawContext& context) = 0;

  // The title bar along the top, as Haiku's tab slides (optional)

  /// Slides the title bar \a offset pixels from the frame's left; true if it
  /// moved. The default does not slide and gives false. The frames of the
  /// ported looks keep the bar within the frame and ignore NaN.
  /// \param offset The title bar's distance from the frame's left, in logical
  /// pixels.
  /// \return true if the title bar moved; false by default.
  virtual bool set_tab_offset(float offset);
  /// Pixels from the frame's left; 0 by default.
  /// \return The title bar's distance from the frame's left, in logical pixels;
  /// 0 by default.
  [[nodiscard]] virtual float tab_offset() const;

 protected:
  /// The window's state changed as \a change says: the decorator lays itself
  /// out anew.
  /// \param change What changed.
  virtual void state_changed(Change change) = 0;

  /// The text system to measure the title with.
  /// \return The text system given to the constructor.
  [[nodiscard]] const text::TextSystem& text() const;

 private:
  const text::TextSystem& text_;
  WindowLook window_look_ = WindowLook::titled;
  WindowFlags flags_;
  std::string title_;
  bool focus_ = false;
  gfx::Size content_size_{0, 0};
  Region pressed_ = Region::none;
  Region hover_ = Region::none;
};

}  // namespace ngui::look
