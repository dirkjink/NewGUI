/*
 * Copyright 2009, Axel Dörfler, axeld@pinc-software.de.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include <libngui/clock.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::widgets::details {
class ToolTipPopup;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class TextView;

/*! A tooltip: a view shown near the mouse when it rests over a view
    (Haiku's BToolTip). View::set_tool_tip() gives a view one;
    Window shows it in a popup of the window after
    ToolTipManager::show_delay() and hides it when the mouse moves or a key
    is pressed.

    Differences to Haiku: the tooltip owns its content view, given to the
    constructor (Haiku's subclasses override View()); views share a tooltip
    through std::shared_ptr instead of BReferenceable. A tooltip is shown in
    one window at a time; its content is changed from the thread of that
    window, or while it is not shown (Haiku locked the looper).
*/
class LIBNGUI_EXPORT ToolTip {
 public:
  explicit ToolTip(std::unique_ptr<View> view);
  /*!< A tooltip showing \a view, which it owns: below
       and right of the mouse (alignment Right, Bottom),
       at the big spacing from it, not sticky. */
  virtual ~ToolTip();
  /*!< Destroys the content view. */

  ToolTip(const widgets::ToolTip&) = delete;
  widgets::ToolTip& operator=(const widgets::ToolTip&) = delete;

  View* view() const;
  /*!< The content view; while shown, a child of the
       popup. */

  virtual void set_sticky(bool enable);
  /*!< A sticky tooltip follows the mouse and stays
       when a key is pressed; it hides when the mouse
       leaves the view. */
  bool is_sticky() const;
  /*!< It is sticky. */
  void set_mouse_relative_location(gfx::Point location);
  /*!< The distance from the mouse in both
       directions. */
  gfx::Point mouse_relative_location() const;
  /*!< The distance from the mouse. */
  void set_alignment(layout::Alignment alignment);
  /*!< Which side of the mouse it prefers: Left, Center
       or Right; Top, Middle or Bottom. Where it does not
       fit on the screen, it goes to the other side. */
  layout::Alignment alignment() const;
  /*!< The preferred side. */

  virtual void attached_to_window();
  /*!< Hook: it is about to be shown. */
  virtual void detached_from_window();
  /*!< Hook: it was hidden. */

 protected:
  void content_changed();
  /*!< Tells the popup that shows it that its size may
       have changed; it is placed anew. */

 private:
  friend class details::ToolTipPopup;

  std::unique_ptr<View> owned_view_;
  // while not shown
  View* view_;
  details::ToolTipPopup* shown_in_ = nullptr;
  gfx::Point relative_location_;
  layout::Alignment alignment_ = {layout::HorizontalAlignment::right,
                                  layout::VerticalAlignment::bottom};
  bool is_sticky_ = false;
};

/*! A tooltip of text (Haiku's BTextToolTip): a read-only TextView without
    word wrap, in the palette's tooltip colors. */
class LIBNGUI_EXPORT TextToolTip : public ToolTip {
 public:
  explicit TextToolTip(std::string_view text);
  /*!< A tooltip showing \a text; lines break at
       '\\n'. */

  std::string text() const;
  /*!< The text. */
  void set_text(std::string_view text);
  /*!< Changes the text; a shown tooltip takes the new
       size. */

 private:
  TextView* text_view_;
};

/*! The settings of tooltips (Haiku's BToolTipManager): how long the mouse
    rests before a tooltip shows, how long a hidden one stays. Thread-safe.

    Differences to Haiku: the tooltip is a popup of the window of its view,
    not a window of its own with its own thread; show_tip() and hide_tip()
    act on the window of the calling thread.
*/
class LIBNGUI_EXPORT ToolTipManager {
 public:
  static ToolTipManager* manager();
  /*!< The manager of the application. */

  void show_tip(std::shared_ptr<widgets::ToolTip> tip, gfx::Point where,
                const View* owner);
  /*!< Shows \a tip for \a owner at \a where on the
       screen, in a popup of \a owner's window; from that
       window's thread. A tip already shown for the same
       tooltip only moves. */
  void hide_tip();
  /*!< Hides the tooltip of the calling thread's window,
       after hide_delay(). */

  void set_show_delay(Clock::Time delay);
  /*!< The rest before a tooltip shows, 10 ms .. 3 s
       (750 ms by default). */
  Clock::Time show_delay() const;
  /*!< The rest before a tooltip shows. */
  void set_hide_delay(Clock::Time delay);
  /*!< How long a hidden tooltip stays before it closes,
       0 .. 0.5 s (50 ms by default); shown again in that
       time it stays open. */
  Clock::Time hide_delay() const;
  /*!< How long a hidden tooltip stays. */

 private:
  ToolTipManager() = default;
};

}  // namespace ngui::widgets
