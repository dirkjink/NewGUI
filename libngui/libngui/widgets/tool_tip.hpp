// SPDX-FileCopyrightText: 2009 Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ToolTip: a view shown near the mouse when it rests over a view;
/// TextToolTip and ToolTipManager.

#include <libngui/clock.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::widgets::details {
class ToolTipPopup;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class TextView;

/// A tooltip: a view shown near the mouse when it rests over a view (Haiku's
/// BToolTip). View::set_tool_tip() gives a view one; Window shows it in a popup
/// of the window after ToolTipManager::show_delay() and hides it when the mouse
/// moves or a key is pressed.
///
/// Differences to Haiku: the tooltip owns its content view, given to the
/// constructor (Haiku's subclasses override View()); views share a tooltip
/// through std::shared_ptr instead of BReferenceable. A tooltip is shown in one
/// window at a time: views of several windows may share one, and while one
/// window shows it, another shows nothing for it. Its content and its
/// settings (set_sticky(), set_mouse_relative_location(), set_alignment()) are
/// changed on the window's thread of the one window that may show it, or while
/// no window can show it: a tooltip that views of several windows share is
/// changed before it is shared, since any of their threads may begin to show it
/// (Haiku locked the looper).
class LIBNGUI_EXPORT ToolTip {
 public:
  /// A tooltip showing \a view, which it owns: below and right of the mouse
  /// (alignment Right, Bottom), at the big spacing from it, not sticky.
  /// \param view The content view, taken over by the tooltip.
  explicit ToolTip(std::unique_ptr<View> view);
  /// Destroys the content view.
  virtual ~ToolTip();
  ToolTip(const ToolTip&) = delete;
  ToolTip& operator=(const ToolTip&) = delete;
  ToolTip(ToolTip&&) = delete;
  ToolTip& operator=(ToolTip&&) = delete;

  /// The content view; while shown, a child of the popup.
  /// \return The content view, owned by the tooltip (a child of the popup while
  /// shown).
  [[nodiscard]] View* view();
  /// As above, for a tooltip that is only read (ADR-162).
  /// \return The content view, owned by the tooltip (a child of the popup while
  /// shown).
  [[nodiscard]] const View* view() const;

  /// A sticky tooltip follows the mouse and stays when a key is pressed; it
  /// hides when the mouse leaves the view.
  /// \param enable true to make the tooltip sticky, false for a normal one.
  virtual void set_sticky(bool enable);
  /// It is sticky.
  /// \return true if the tooltip is sticky, false otherwise (the default).
  [[nodiscard]] bool is_sticky() const;
  /// The distance from the mouse in both directions.
  /// \param location The horizontal and vertical distance from the mouse, in
  /// logical pixels.
  void set_mouse_relative_location(gfx::Point location);
  /// The distance from the mouse.
  /// \return The horizontal and vertical distance from the mouse, in logical
  /// pixels; the look's big spacing by default.
  [[nodiscard]] gfx::Point mouse_relative_location() const;
  /// Which side of the mouse it prefers: Left, Center or Right; Top, Middle or
  /// Bottom. Where it does not fit on the screen: horizontally it is moved to
  /// the screen's edge on the same side; vertically it goes to the other side
  /// of the mouse, and where it fits on neither side, it is moved onto the
  /// screen (as in Haiku).
  /// \param alignment The preferred horizontal and vertical side of the mouse.
  void set_alignment(layout::Alignment alignment);
  /// The preferred side.
  /// \return The preferred horizontal and vertical side of the mouse; right and
  /// bottom by default.
  [[nodiscard]] layout::Alignment alignment() const;

  /// Hook: it is about to be shown; its view is in the popup already. It may
  /// show another tooltip (ToolTipManager::show_tip()), which closes this one.
  virtual void attached_to_window();
  /// Hook: it was hidden and has its view back. It may show a tooltip again,
  /// this one included.
  virtual void detached_from_window();

 protected:
  /// Tells the popup that shows it that its size may have changed; it is placed
  /// anew.
  void content_changed();

 private:
  friend class details::ToolTipPopup;

  // the view while it is not shown; the popup that shows it owns it then
  std::unique_ptr<View> owned_view_;
  View* view_;
  details::ToolTipPopup* shown_in_ = nullptr;
  gfx::Point relative_location_{};
  layout::Alignment alignment_ = {
      .horizontal = layout::HorizontalAlignment::right,
      .vertical = layout::VerticalAlignment::bottom};
  bool is_sticky_ = false;
};

/// A tooltip of text (Haiku's BTextToolTip): a read-only TextView without word
/// wrap, in the palette's tooltip colors.
class LIBNGUI_EXPORT TextToolTip : public ToolTip {
 public:
  /// A tooltip showing \a text; lines break at '\\n'.
  /// \param text The text to show; may be empty.
  explicit TextToolTip(std::string_view text);

  /// The text.
  /// \return A copy of the text shown.
  [[nodiscard]] std::string text() const;
  /// Changes the text; a shown tooltip takes the new size.
  /// \param text The new text; lines break at '\\n'.
  void set_text(std::string_view text);

 private:
  TextView* text_view_;
};

/// The settings of tooltips (Haiku's BToolTipManager): how long the mouse rests
/// before a tooltip shows, how long a hidden one stays. Thread-safe.
///
/// Differences to Haiku: the tooltip is a popup of the window of its view, not
/// a window of its own with its own thread; show_tip() and hide_tip() act on
/// the window of the calling thread.
class LIBNGUI_EXPORT ToolTipManager {
 public:
  /// The manager of the application.
  /// \return The application's manager; never nullptr, valid for the life of
  /// the process.
  [[nodiscard]] static ToolTipManager* manager();

  /// Shows \a tip for \a owner at \a where on the screen, in a popup of
  /// \a owner's window; from that window's thread. A tip already shown for the
  /// same tooltip only moves.
  /// \param tip The tooltip to show; shared with the views that have it.
  /// \param where The position of the mouse, in screen coordinates.
  /// \param owner The view the tooltip belongs to; nothing happens if it is
  /// nullptr or not in a window.
  static void show_tip(std::shared_ptr<widgets::ToolTip> tip, gfx::Point where,
                       const View* owner);
  /// Hides the tooltip of the calling thread's window, after hide_delay().
  static void hide_tip();

  /// The rest before a tooltip shows, 10 ms .. 3 s (750 ms by default).
  /// \param delay The new delay, in microseconds; clamped to 10 ms .. 3 s.
  static void set_show_delay(Clock::Time delay);
  /// The rest before a tooltip shows.
  /// \return The delay before a tooltip shows, in microseconds.
  [[nodiscard]] static Clock::Time show_delay();
  /// How long a hidden tooltip stays before it closes, 0 .. 0.5 s (50 ms by
  /// default); shown again in that time it stays open.
  /// \param delay The new delay, in microseconds; clamped to 0 .. 0.5 s.
  static void set_hide_delay(Clock::Time delay);
  /// How long a hidden tooltip stays.
  /// \return How long a hidden tooltip stays, in microseconds.
  [[nodiscard]] static Clock::Time hide_delay();

 private:
  ToolTipManager() = default;
};

}  // namespace ngui::widgets
