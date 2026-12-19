/*
 * Copyright 2009-2012, Axel Dörfler, axeld@pinc-software.de.
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/app_defs.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>

#include <cstdint>
#include <memory>

namespace ngui {
class View;
class Window;
}  // namespace ngui

namespace ngui::widgets {
class ToolTip;
}  // namespace ngui::widgets

namespace ngui::widgets::details {

// The hide delay passed (Haiku's kMsgCloseToolTip): a hidden tooltip
// closes. Sent to the window.
inline constexpr std::uint32_t tool_tip_close = four_char_code("_TTC");

// The show delay passed since the mouse last moved: the window checks
// whether it rested (then msg_mouse_idle to the view under it).
inline constexpr std::uint32_t mouse_idle_check = four_char_code("_MIC");

// The tooltip of a window (Haiku's ToolTipWindow with its ToolTipView):
// shown in a popup of the window, at most one at a time. Used on the
// window's thread only.
class ToolTipPopup {
 public:
  explicit ToolTipPopup(Window* window);
  ~ToolTipPopup();

  ToolTipPopup(const ToolTipPopup&) = delete;
  ToolTipPopup& operator=(const ToolTipPopup&) = delete;
  ToolTipPopup(ToolTipPopup&&) = delete;
  ToolTipPopup& operator=(ToolTipPopup&&) = delete;

  // Shows \a tip for \a owner at \a where (screen); the tip already
  // shown only moves there and stays.
  void show(const std::shared_ptr<widgets::ToolTip>& tip, gfx::Point where,
            const View* owner);
  // Closes after the hide delay, unless shown again.
  void hide();
  // Closes at once and gives the tip its view back.
  void close();
  // tool_tip_close: closes if still hidden.
  void close_if_hidden();
  // The window closes its popups for good: closes like close() and shows
  // no tip any more, also not from the hook of the tip that closes.
  void retire();

  // The mouse moved to \a where (screen) anywhere in the window: a
  // sticky tip follows, another one hides.
  void mouse_moved(gfx::Point where);
  // The mouse moved over the tooltip itself (Haiku's B_ENTERED_VIEW
  // on the ToolTipView): a sticky tip follows, another one closes.
  void mouse_moved_over(gfx::Point where);
  // A key went down: a tip that is not sticky hides.
  void key_down();
  // \a view leaves the window: its tip closes.
  void view_detached(const View* view);
  // The tip's content changed its size.
  void content_changed();

  [[nodiscard]] View* popup() const;
  [[nodiscard]] const View* owner() const;

 private:
  void reset_frame(gfx::Point where);

  Window* window_;
  std::shared_ptr<widgets::ToolTip> tip_;
  const View* owner_ = nullptr;
  // the popup's root, while shown
  View* view_ = nullptr;
  gfx::Point where_ = {0, 0};
  bool hidden_ = false;
  // the window closes: nothing is shown any more
  bool retired_ = false;
  std::unique_ptr<MessageRunner> closer_;
};

}  // namespace ngui::widgets::details
